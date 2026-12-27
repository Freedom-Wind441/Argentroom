// Argentroom — native file import. The original bytes are kept verbatim.
import Foundation
import CryptoKit
import UniformTypeIdentifiers

/// Start the security scope synchronously in the picker callback. Hold it
/// through coordinated background I/O, then release it exactly once.
final class ProviderFileRead:@unchecked Sendable {
    let source:URL
    private let lock=NSLock()
    private var scoped:Bool
    init(_ source:URL){self.source=source;scoped=source.startAccessingSecurityScopedResource()}
    func close(){
        lock.lock()
        let release=scoped
        scoped=false
        lock.unlock()
        if release{source.stopAccessingSecurityScopedResource()}
    }
    deinit{close()}
    func coordinated<T>(_ read:@escaping (URL)throws->T)throws->T{
        var coordinationError:NSError?
        var result:Result<T,Error>?
        NSFileCoordinator(filePresenter:nil).coordinate(readingItemAt:source,options:.withoutChanges,error:&coordinationError){url in
            result=Result{try read(url)}
        }
        if let coordinationError{throw coordinationError}
        guard let result else{throw StudioError.native("文件提供者未返回原始资源。")}
        return try result.get()
    }
}

final class RawDocument: @unchecked Sendable {
    let url: URL
    let name: String
    let sha256: String
    private let directory: URL
    private init(url:URL,name:String,sha256:String,directory:URL){
        self.url=url; self.name=name; self.sha256=sha256; self.directory=directory
    }
    deinit { try? FileManager.default.removeItem(at:directory) }

    static let extensions: Set<String> = ["dng","cr2","cr3","crw","nef","nrw","arw","srf","sr2","raf","rw2","rw1","orf","ori","3fr","iiq","pef","erf","mrw","mos","rwl","x3f","raw"]
    static func isRaw(_ url:URL)->Bool{
        if extensions.contains(url.pathExtension.lowercased()){return true}
        let values=try? url.resourceValues(forKeys:[.contentTypeKey])
        return values?.contentType?.conforms(to:.rawImage) ?? false
    }
    /// The URL returned by the system file picker is accessed only during this
    /// synchronous copy. No access to the provider persists after selection.
    static func importFile(_ source:URL) throws -> RawDocument {
        let access=ProviderFileRead(source)
        defer{access.close()}
        return try importFile(access)
    }
    static func importFile(_ access:ProviderFileRead) throws -> RawDocument {
        try access.coordinated{source in
            try snapshot(source,originalName:access.source.lastPathComponent)
        }
    }
    /// The app-owned project store holds its deletion lock while this
    /// independent working snapshot is copied. Keep the real camera suffix.
    static func importStoredFile(_ source:URL,originalName:String)throws->RawDocument{
        try snapshot(source,originalName:originalName)
    }
    private static func snapshot(_ source:URL,originalName:String) throws -> RawDocument {
        let root=FileManager.default.temporaryDirectory.appendingPathComponent("Argentroom-RAW",isDirectory:true)
        let dir=root.appendingPathComponent(UUID().uuidString,isDirectory:true)
        try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:true)
        var published=false
        defer{if !published{try? FileManager.default.removeItem(at:dir)}}
        let suffix=(originalName as NSString).pathExtension.lowercased()
        let destination=dir.appendingPathComponent("original."+suffix)
        guard FileManager.default.createFile(atPath:destination.path,contents:nil) else{throw StudioError.invalidImage}
        let input=try FileHandle(forReadingFrom:source);defer{try? input.close()}
        let output=try FileHandle(forWritingTo:destination);defer{try? output.close()}
        var digest=SHA256(), total=0
        while let chunk=try input.read(upToCount:1_048_576),!chunk.isEmpty {
            try Task.checkCancellation()
            total += chunk.count
            guard total<=512*1024*1024 else{throw StudioError.native("RAW 原片超过当前 512 MiB 安全上限。")}
            digest.update(data:chunk);try output.write(contentsOf:chunk)
        }
        guard total>0 else{throw StudioError.invalidImage}
        try output.synchronize()
        let expected=digest.finalize().map{String(format:"%02x",$0)}.joined()
        // Re-read the private snapshot rather than trusting a write return.
        let check=try FileHandle(forReadingFrom:destination);defer{try? check.close()}
        var second=SHA256()
        while let chunk=try check.read(upToCount:1_048_576),!chunk.isEmpty{
            try Task.checkCancellation();second.update(data:chunk)
        }
        guard second.finalize().map({String(format:"%02x",$0)}).joined()==expected else{
            throw StudioError.native("原片复制校验失败。")
        }
        published=true
        return RawDocument(url:destination,name:originalName,sha256:expected,directory:dir)
    }
}
