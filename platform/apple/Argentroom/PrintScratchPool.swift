// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation
import Darwin

/// A process owns each new job directory. Recovery only examines the previous
/// process's dedicated scratch namespace before any new owner is allocated.
/// A PhotoKit transaction with unknown outcome is NEVER replayed here.
final class PrintScratchPool:@unchecked Sendable{
    private static let basename="Argentroom-Print-Jobs-v1"
    private static let photoName="Argentroom.jpg"
    private static let pendingName="photo-library-pending"
    private static let grace:TimeInterval=24*60*60
    static let shared:PrintScratchPool={
        let temp=FileManager.default.temporaryDirectory
        return PrintScratchPool(root:temp.appendingPathComponent(basename,isDirectory:true),legacyParent:temp)
    }()
    private let root:URL
    private let lock=NSLock()
    private var recoveryNotice:Int

    init(root:URL,legacyParent:URL?=nil,now:Date=Date()){
        self.root=root
        let fm=FileManager.default
        var pending=0
        if Self.realDirectory(root),let entries=try? fm.contentsOfDirectory(at:root,includingPropertiesForKeys:nil){
            for entry in entries{
                guard UUID(uuidString:entry.lastPathComponent) != nil,
                      let record=Self.inspect(entry,legacy:false) else{continue}
                if record.pending{pending+=1}
                // An encoded file not yet committed can be removed now.
                // PhotoKit may outlive our process: retain unknown commits
                // through a conservative grace interval without retrying.
                if !record.pending || now.timeIntervalSince(record.modified)>=Self.grace{
                    try? fm.removeItem(at:entry)
                }
            }
        }
        if let legacyParent,Self.realDirectory(legacyParent),
           let entries=try? fm.contentsOfDirectory(at:legacyParent,includingPropertiesForKeys:nil){
            let prefix="Argentroom-Print-"
            for entry in entries{
                let name=entry.lastPathComponent
                guard name.hasPrefix(prefix),UUID(uuidString:String(name.dropFirst(prefix.count))) != nil,
                      let record=Self.inspect(entry,legacy:true),
                      now.timeIntervalSince(record.modified)>=Self.grace else{continue}
                // Older app builds had no pending marker. Keep recent jobs.
                try? fm.removeItem(at:entry)
            }
        }
        recoveryNotice=pending
    }
    private static func realDirectory(_ url:URL)->Bool{
        guard let data=try? url.resourceValues(forKeys:[.isDirectoryKey,.isSymbolicLinkKey]) else{return false}
        return data.isDirectory==true && data.isSymbolicLink != true
    }
    private static func inspect(_ directory:URL,legacy:Bool)->(pending:Bool,modified:Date)?{
        guard realDirectory(directory),
              let children=try? FileManager.default.contentsOfDirectory(at:directory,includingPropertiesForKeys:nil),
              let modified=try? directory.resourceValues(forKeys:[.contentModificationDateKey]).contentModificationDate else{return nil}
        var pending=false
        for child in children{
            let name=child.lastPathComponent
            guard name==photoName || (!legacy && name==pendingName),
                  let values=try? child.resourceValues(forKeys:[.isRegularFileKey,.isSymbolicLinkKey]),
                  values.isRegularFile==true,values.isSymbolicLink != true else{return nil}
            if name==pendingName{pending=true}
        }
        return(pending,modified)
    }
    func takeRecoveryNotice()->Int{
        lock.lock();defer{lock.unlock()}
        let count=recoveryNotice;recoveryNotice=0
        return count
    }
    func allocate()->(directory:URL,url:URL){
        lock.lock();defer{lock.unlock()}
        // Both paths remain private; actual creation is checked by the encoder.
        let directory=root.appendingPathComponent(UUID().uuidString,isDirectory:true)
        return(directory,directory.appendingPathComponent(Self.photoName))
    }
    func create(_ directory:URL)throws{
        lock.lock();defer{lock.unlock()}
        guard directory.deletingLastPathComponent().standardizedFileURL==root.standardizedFileURL,
              UUID(uuidString:directory.lastPathComponent) != nil else{throw StudioError.invalidImage}
        let fm=FileManager.default
        if !Self.realDirectory(root){
            // If root already exists as a non-directory or symlink, do not follow it.
            try fm.createDirectory(at:root,withIntermediateDirectories:false)
        }
        guard Self.realDirectory(root) else{throw StudioError.invalidImage}
        try fm.createDirectory(at:directory,withIntermediateDirectories:false)
    }
    static func markPhotoLibraryStarted(directory:URL)throws{
        guard realDirectory(directory) else{throw StudioError.invalidImage}
        let marker=directory.appendingPathComponent(pendingName)
        // The final marker name exists before any OS commit attempt. A crash
        // during its one-byte write leaves an empty marker, which is still
        // conservatively considered pending. No hidden temporary generations.
        let fd=open(marker.path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0o600)
        guard fd>=0 else{throw StudioError.native("无法记录相册写入事务。")}
        defer{close(fd)}
        var byte:UInt8=1
        guard Darwin.write(fd,&byte,1)==1,fsync(fd)==0 else{
            throw StudioError.native("无法持久记录相册写入事务。")
        }
    }
}
