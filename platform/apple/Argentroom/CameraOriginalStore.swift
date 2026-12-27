// Argentroom — preserve the camera's exact original independently of editing.
// GPL-3.0-or-later.
import Foundation
import CryptoKit

enum CameraSource: String, CaseIterable, Identifiable, Sendable {
    case bayerRAW, appleProRAW, jpeg
    var id:String {rawValue}
    var title:String {
        switch self{case .bayerRAW:return "RAW";case .appleProRAW:return "ProRAW";case .jpeg:return "JPEG"}
    }
    var isRaw:Bool{self != .jpeg}
    var fileExtension:String{isRaw ? "dng":"jpg"}
    // This is only a container guard; AVCapturePhoto.isRawPhoto separately
    // establishes the acquisition route, and LibRaw performs actual decoding.
    func matchesContainer(_ data:Data)->Bool{
        let header=Array(data.prefix(4))
        guard header.count==4 else{return false}
        switch self{
        case .bayerRAW,.appleProRAW:return header == [0x49,0x49,0x2a,0] || header == [0x4d,0x4d,0,0x2a]
        case .jpeg:return header[0]==0xff && header[1]==0xd8 && header[2]==0xff
        }
    }
}

enum CameraOriginalStore {
    /// Writes into this app's Files-visible Documents only. No upload, photo
    /// library permission or implicit export. If processing fails, the user
    /// can still recover the camera original through Files.
    static func preserve(_ data:Data,source:CameraSource,directory:URL?=nil)throws->URL{
        guard !data.isEmpty,data.count<=512*1024*1024,source.matchesContainer(data)
        else{throw StudioError.native("相机没有返回所选格式的有效原片。")}
        let root:URL
        if let directory{root=directory}
        else{
            root=try FileManager.default.url(for:.documentDirectory,in:.userDomainMask,appropriateFor:nil,create:true)
                .appendingPathComponent("Argentroom Originals",isDirectory:true)
        }
        try FileManager.default.createDirectory(at:root,withIntermediateDirectories:true)
        let url=root.appendingPathComponent("Argentroom-\(UUID().uuidString).\(source.fileExtension)")
        var published=false
        defer{if !published{try? FileManager.default.removeItem(at:url)}}
        let expected=SHA256.hash(data:data)
        try data.write(to:url,options:.atomic)
        let handle=try FileHandle(forReadingFrom:url);defer{try? handle.close()}
        var verified=SHA256(),count=0
        while let chunk=try handle.read(upToCount:1_048_576),!chunk.isEmpty{
            count+=chunk.count;verified.update(data:chunk)
        }
        guard count==data.count,verified.finalize()==expected else{
            throw StudioError.native("原片写入校验失败，请重新拍摄。")
        }
        published=true;return url
    }
}
