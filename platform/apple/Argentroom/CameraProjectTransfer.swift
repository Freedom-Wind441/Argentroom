// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation
import CryptoKit

/// A verified imported Android container. Owns only a temporary original;
/// the personal project store will publish its independent durable copy.
/// Full foreign recipe bytes are retained verbatim, even when this native
/// version cannot interpret some geometry, masks, or advanced print controls.
final class CameraProjectTransfer:@unchecked Sendable {
    static let magic=Data([65,82,71,80,82,79,74,1])
    static let headerLimit=4*1024*1024+32*1024
    let source:URL
    let name:String
    let hash:String
    let bytes:Int
    let manifest:Data
    let recipe:Recipe
    let isRaw:Bool
    let compatibility:String
    private let directory:URL
    deinit{try? FileManager.default.removeItem(at:directory)}
    private static func hex(_ value:SHA256.Digest)->String{
        value.map{String(format:"%02x",$0)}.joined()
    }
    private static func string<T>(_ value:T)->String{
        withUnsafeBytes(of:value){String(decoding:$0.prefix(while:{$0 != 0}),as:UTF8.self)}
    }
    /// The common parser validates bounded, exact-length identity and recipe
    /// fields. Neither the parser nor a provider file name is trusted for IO.
    static func projection(_ manifest:Data)throws->ARCameraProjectInfo{
        var info=ARCameraProjectInfo()
        let result=manifest.withUnsafeBytes{buf in
            ar_camera_project_manifest(buf.bindMemory(to:UInt8.self).baseAddress,buf.count,&info)
        }
        guard result==0 else{throw StudioProjectFailure.invalid}
        return info
    }
    static func sourceIdentity(_ manifest:Data)throws->(String,Int,Bool){
        let info=try projection(manifest)
        return(string(info.source_sha256),Int(info.source_bytes),info.is_raw != 0)
    }
    private init(source:URL,directory:URL,manifest:Data,info:ARCameraProjectInfo)throws{
        self.source=source;self.directory=directory;self.manifest=manifest
        name=Self.string(info.source_name);hash=Self.string(info.source_sha256)
        bytes=Int(info.source_bytes);isRaw=info.is_raw != 0
        var r=Recipe()
        if info.recipe_state==2 {
            r.film=Self.string(info.film_id);r.paperID=Self.string(info.print_id)
            r.filmEV=info.film_ev;r.paperEV=info.paper_ev
            r.highlights=info.highlights;r.shadows=info.shadows;r.whites=info.whites;r.blacks=info.blacks
            r.halo=info.halation;r.headroom=info.headroom
            r.grain=info.grain != 0;r.autoExposure=info.auto_exposure != 0
            if isRaw,let mode=RawWhiteBalance(rawValue:Int(info.raw_white_balance)){
                r.rawImport=RawImportSettings(mode:mode,temperature:info.raw_temperature,tint:info.raw_tint)
            }
            if info.crop_active != 0 {
                r.crop=NativeCrop(centerX:info.crop_center_x,centerY:info.crop_center_y,sizeX:info.crop_size_x,sizeY:info.crop_size_y)
            }
            if let format=FilmFrameFormat(rawValue:Self.string(info.frame_format)){
                r.frame=FilmFrame(format:format,fog:info.frame_fog,leaks:info.frame_leaks)
            }
        }
        // Reject a native projection beyond local control limits instead of
        // silently clamping values or changing the preserved foreign recipe.
        try StudioLookStore.validate(r)
        recipe=r
        var omitted=[String]()
        if info.has_unmapped_geometry != 0{omitted.append("裁切/方向")}
        if info.has_unmapped_masks != 0{omitted.append("局部蒙版")}
        if info.has_unmapped_stamp != 0{omitted.append("片边文字")}
        let base=info.recipe_state==2
            ? "Android 工程：原片和完整配方已保留；载入当前支持的显影参数，其他高级控制可能不同。"
            : "Android 工程：完整原片，无已编辑配方；当前使用本机默认显影。"
        compatibility=omitted.isEmpty ? base:base+"待适配："+omitted.joined(separator:"、")+"。"
    }
    static func read(_ access:ProviderFileRead)throws->CameraProjectTransfer{
        try access.coordinated{url in try read(url)}
    }
    static func exact(_ file:FileHandle,_ count:Int)throws->Data{
        var data=Data();data.reserveCapacity(count)
        while data.count<count {
            try Task.checkCancellation()
            guard let part=try file.read(upToCount:count-data.count),!part.isEmpty else{
                throw StudioProjectFailure.changed
            }
            data.append(part)
        }
        return data
    }
    static func read(_ file:URL)throws->CameraProjectTransfer{
        let source=try FileHandle(forReadingFrom:file);defer{try? source.close()}
        let prefix=try exact(source,12)
        guard prefix.prefix(8)==magic else{throw StudioProjectFailure.invalid}
        let count=prefix.suffix(4).reduce(0){($0<<8)|Int($1)}
        guard count>0,count<=headerLimit else{throw StudioProjectFailure.invalid}
        let manifest=try exact(source,count)
        let info=try projection(manifest)
        let bytes=Int(info.source_bytes)
        let root=FileManager.default.temporaryDirectory.appendingPathComponent("Argentroom-Portable",isDirectory:true)
        let directory=root.appendingPathComponent(UUID().uuidString,isDirectory:true)
        try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
        var keep=false
        defer{if !keep{try? FileManager.default.removeItem(at:directory)}}
        let free=try directory.resourceValues(forKeys:[.volumeAvailableCapacityForImportantUsageKey,.volumeAvailableCapacityKey])
        if let available=free.volumeAvailableCapacityForImportantUsage ?? free.volumeAvailableCapacity.map({Int64($0)}),
           available<Int64(bytes)*3+64*1024*1024{throw StudioProjectFailure.capacity}
        let target=directory.appendingPathComponent(info.is_raw != 0 ? "source.dng":"source.jpg")
        guard FileManager.default.createFile(atPath:target.path,contents:nil) else{throw StudioProjectFailure.unavailable}
        let output=try FileHandle(forWritingTo:target)
        var closed=false
        defer{if !closed{try? output.close()}}
        var body=SHA256(),original=SHA256()
        body.update(data:prefix);body.update(data:manifest)
        var remaining=bytes,first=true
        while remaining>0 {
            let chunk=try exact(source,min(65_536,remaining))
            if first {
                first=false
                let signature=Array(chunk.prefix(4))
                let valid=info.is_raw != 0 ? signature==[73,73,42,0] || signature==[77,77,0,42]
                    : signature.prefix(3).elementsEqual([255,216,255])
                guard valid else{throw StudioProjectFailure.invalid}
            }
            try output.write(contentsOf:chunk)
            body.update(data:chunk);original.update(data:chunk);remaining-=chunk.count
        }
        guard hex(original.finalize())==string(info.source_sha256),
              try exact(source,32)==Data(body.finalize()),
              (try source.read(upToCount:1))?.isEmpty != false else{throw StudioProjectFailure.changed}
        try output.synchronize();try output.close();closed=true
        // Re-read the flushed staged bytes. No visible record, native decoder
        // or photo association can run before both hashes and EOF pass.
        let check=try FileHandle(forReadingFrom:target);defer{try? check.close()}
        var disk=SHA256(),total=0
        while let chunk=try check.read(upToCount:65_536),!chunk.isEmpty{
            try Task.checkCancellation();total+=chunk.count;disk.update(data:chunk)
        }
        guard total==bytes,hex(disk.finalize())==string(info.source_sha256)else{throw StudioProjectFailure.changed}
        let result=try CameraProjectTransfer(source:target,directory:directory,manifest:manifest,info:info)
        keep=true;return result
    }
    func workingSource()throws->StudioProjectSource{
        if isRaw {
            let doc=try RawDocument.importStoredFile(source,originalName:name)
            guard doc.sha256==hash else{throw StudioProjectFailure.changed}
            return .raw(doc)
        }
        let data=try Data(contentsOf:source)
        guard data.count==bytes,Self.hex(SHA256.hash(data:data))==hash else{throw StudioProjectFailure.changed}
        return .photo(data,name:name)
    }
}

/// A prepared transport copy, separate from the private project store. The
/// sharing controller keeps this owner alive until the system finishes.
final class OriginalCameraPackage:Identifiable,@unchecked Sendable {
    let id=UUID()
    let url:URL
    private let directory:URL
    private init(url:URL,directory:URL){self.url=url;self.directory=directory}
    deinit{try? FileManager.default.removeItem(at:directory)}
    static func make(manifest:Data,source:URL)throws->OriginalCameraPackage{
        let info=try CameraProjectTransfer.projection(manifest)
        let (sourceHash,count,_)=try CameraProjectTransfer.sourceIdentity(manifest)
        guard manifest.count<=CameraProjectTransfer.headerLimit,count>0 else{throw StudioProjectFailure.invalid}
        let base=FileManager.default.temporaryDirectory.appendingPathComponent("Argentroom-Share",isDirectory:true)
        let directory=base.appendingPathComponent(UUID().uuidString,isDirectory:true)
        try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
        var keep=false
        defer{if !keep{try? FileManager.default.removeItem(at:directory)}}
        let space=try directory.resourceValues(forKeys:[.volumeAvailableCapacityForImportantUsageKey,.volumeAvailableCapacityKey])
        if let available=space.volumeAvailableCapacityForImportantUsage ?? space.volumeAvailableCapacity.map({Int64($0)}),
            available<Int64(count)+Int64(manifest.count)+64*1024*1024{throw StudioProjectFailure.capacity}
        let sourceName=withUnsafeBytes(of:info.source_name){String(decoding:$0.prefix(while:{$0 != 0}),as:UTF8.self)}
        let label=(sourceName as NSString).deletingPathExtension+".argentroom"
        let destination=directory.appendingPathComponent(label)
        guard FileManager.default.createFile(atPath:destination.path,contents:nil) else{throw StudioProjectFailure.unavailable}
        let input=try FileHandle(forReadingFrom:source);defer{try? input.close()}
        let output=try FileHandle(forWritingTo:destination)
        var closed=false;defer{if !closed{try? output.close()}}
        var prefix=CameraProjectTransfer.magic
        var length=UInt32(manifest.count).bigEndian
        withUnsafeBytes(of:&length){prefix.append(contentsOf:$0)}
        var body=SHA256(),raw=SHA256()
        body.update(data:prefix);body.update(data:manifest)
        try output.write(contentsOf:prefix);try output.write(contentsOf:manifest)
        var total=0
        while let data=try input.read(upToCount:65_536),!data.isEmpty{
            try Task.checkCancellation()
            total+=data.count
            guard total<=count else{throw StudioProjectFailure.changed}
            raw.update(data:data);body.update(data:data);try output.write(contentsOf:data)
        }
        guard total==count,raw.finalize().map({String(format:"%02x",$0)}).joined()==sourceHash
        else{throw StudioProjectFailure.changed}
        // Footer contains the digest of the exact original prefix, manifest
        // bytes and source. Re-read the written package and verify both body
        // digest and EOF before handing it to the native share sheet.
        let footer=Data(body.finalize())
        try output.write(contentsOf:footer);try output.synchronize();try output.close();closed=true
        let verify=try FileHandle(forReadingFrom:destination);defer{try? verify.close()}
        var actual=SHA256(),left=12+manifest.count+count
        while left>0 {
            try Task.checkCancellation()
            guard let chunk=try verify.read(upToCount:min(65_536,left)),!chunk.isEmpty
            else{throw StudioProjectFailure.changed}
            actual.update(data:chunk);left-=chunk.count
        }
        guard Data(actual.finalize())==footer,try CameraProjectTransfer.exact(verify,32)==footer,
              (try verify.read(upToCount:1))?.isEmpty != false else{throw StudioProjectFailure.changed}
        keep=true;return OriginalCameraPackage(url:destination,directory:directory)
    }
}
