import XCTest
import CryptoKit
@testable import Argentroom

final class PrintScratchPoolTests:XCTestCase{
    func testPreviousProcessOnlyCleansOwnedScratchWithoutReplayingLibraryCommit()throws{
        let fm=FileManager.default
        let root=fm.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? fm.removeItem(at:root)}
        try fm.createDirectory(at:root,withIntermediateDirectories:false)
        let originals=root.appendingPathComponent("originals",isDirectory:true)
        try fm.createDirectory(at:originals,withIntermediateDirectories:false)
        let original=originals.appendingPathComponent("camera.dng")
        let content=Data([73,73,42,0,8,0,0,0])
        try content.write(to:original)
        let originalDigest=SHA256.hash(data:content)
        let scratch=root.appendingPathComponent("jobs",isDirectory:true)
        try fm.createDirectory(at:scratch,withIntermediateDirectories:false)
        let now=Date(),old=now.addingTimeInterval(-48*3600)
        func make(pending:Bool,age:Date,legacy:Bool=false)throws->URL{
            let name=(legacy ? "Argentroom-Print-":"")+UUID().uuidString
            let d=(legacy ? root:scratch).appendingPathComponent(name,isDirectory:true)
            try fm.createDirectory(at:d,withIntermediateDirectories:false)
            try Data([0xff,0xd8,0xff]).write(to:d.appendingPathComponent("Argentroom.jpg"))
            if pending{try PrintScratchPool.markPhotoLibraryStarted(directory:d)}
            try fm.setAttributes([.modificationDate:age],ofItemAtPath:d.path)
            return d
        }
        let preCommit=try make(pending:false,age:now)
        let recentUnknown=try make(pending:true,age:now)
        let staleUnknown=try make(pending:true,age:old)
        let oldLegacy=try make(pending:false,age:old,legacy:true)
        let recentLegacy=try make(pending:false,age:now,legacy:true)
        let foreign=try make(pending:false,age:old)
        try fm.createSymbolicLink(at:foreign.appendingPathComponent("other"),withDestinationURL:original)
        let pool=PrintScratchPool(root:scratch,legacyParent:root,now:now)
        XCTAssertEqual(pool.takeRecoveryNotice(),2);XCTAssertEqual(pool.takeRecoveryNotice(),0)
        XCTAssertFalse(fm.fileExists(atPath:preCommit.path))
        XCTAssertFalse(fm.fileExists(atPath:staleUnknown.path))
        XCTAssertFalse(fm.fileExists(atPath:oldLegacy.path))
        XCTAssertTrue(fm.fileExists(atPath:recentUnknown.path))
        XCTAssertTrue(fm.fileExists(atPath:recentLegacy.path))
        XCTAssertTrue(fm.fileExists(atPath:foreign.path))
        XCTAssertEqual(SHA256.hash(data:try Data(contentsOf:original)),originalDigest)
        var lease:EncodedJPEG?=try Raster.sampleChart().encodePrivateJPEG(pool:pool)
        let file=try XCTUnwrap(lease?.url)
        try lease?.markPhotoLibraryStarted()
        XCTAssertTrue(fm.fileExists(atPath:file.path))
        // Normal completion or cancellation releases this current owner's file.
        lease=nil
        XCTAssertFalse(fm.fileExists(atPath:file.path))
        XCTAssertEqual(SHA256.hash(data:try Data(contentsOf:original)),originalDigest)
    }
}
