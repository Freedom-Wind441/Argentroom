// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
import CryptoKit
@testable import Argentroom

final class StudioProjectStoreTests:XCTestCase {
    func testExplicitProjectsShareOriginalButKeepIndependentRecipes()throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer{try? FileManager.default.removeItem(at:root)}
        let store=StudioProjectStore(root:root)
        let data=Data((0..<16384).map{UInt8($0&255)})
        var first=Recipe();first.filmEV=0.7
        var second=first;second.film="kodak_portra_400";second.filmEV = -0.3
        let a=try store.save(name:"第一次",source:.photo(data,name:"original.jpg"),recipe:first,pixelCeiling:12_000_000)
        let b=try store.save(name:"第二次",source:.photo(data,name:"original.jpg"),recipe:second,pixelCeiling:6_000_000)
        XCTAssertNotEqual(a.id,b.id)
        XCTAssertEqual(a.sourceHash,b.sourceHash)
        let originals=root.appendingPathComponent("originals")
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath:originals.path).count,1)
        let (reopened,source)=try store.reopen(a.id)
        XCTAssertEqual(reopened.recipe,first);XCTAssertEqual(reopened.pixelCeiling,12_000_000)
        guard case let .photo(bytes,name)=source else{return XCTFail("wrong source")}
        XCTAssertEqual(bytes,data);XCTAssertEqual(name,"original.jpg")
        let updated=try store.save(name:"第二次修订",source:.photo(data,name:"original.jpg"),recipe:first,pixelCeiling:3_000_000,updating:b.id)
        XCTAssertEqual(updated.id,b.id)
        XCTAssertEqual(updated.created,b.created)
        XCTAssertThrowsError(try store.save(name:"invalid",source:.photo(Data([5]),name:"other.jpg"),
            recipe:first,pixelCeiling:3_000_000,updating:a.id))
        XCTAssertEqual(try store.list().count,2)
        try store.remove(a.id)
        XCTAssertTrue(FileManager.default.fileExists(atPath:originals.appendingPathComponent(a.sourceHash+".bytes").path))
        try store.remove(b.id)
        XCTAssertEqual(try store.list().count,0)
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath:originals.path).count,0)
        XCTAssertEqual(bytes,data,"Open working data remains independent of project deletion")
    }
    func testCorruptedOriginalRefusesOpenAndUpdateWithoutOverwriting()throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer{try? FileManager.default.removeItem(at:root)}
        let store=StudioProjectStore(root:root)
        let source=Data([1,2,3,4])
        let project=try store.save(name:"Keep",source:.photo(source,name:"photo.jpg"),recipe:Recipe(),pixelCeiling:3_000_000)
        let path=root.appendingPathComponent("originals").appendingPathComponent(project.sourceHash+".bytes")
        let corrupt=Data([4,3,2,1]);try corrupt.write(to:path)
        XCTAssertThrowsError(try store.reopen(project.id))
        XCTAssertThrowsError(try store.save(name:"Keep",source:.photo(source,name:"photo.jpg"),
            recipe:Recipe(),pixelCeiling:3_000_000,updating:project.id))
        XCTAssertEqual(try Data(contentsOf:path),corrupt)
        XCTAssertEqual(try store.list().count,1)
    }
    func testRealRawProjectReopensPrivateWorkingSnapshotWithOriginalHash()throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer{try? FileManager.default.removeItem(at:root)}
        let store=StudioProjectStore(root:root)
        let bundle=Bundle(for:Self.self)
        let fixture=try XCTUnwrap(bundle.url(forResource:"sony_a7iii",withExtension:"arw",subdirectory:"Fixtures"))
        let doc=try RawDocument.importFile(fixture)
        let project=try store.save(name:"Sony 原片",source:.raw(doc),recipe:Recipe(),pixelCeiling:12_000_000)
        let (_,working)=try store.reopen(project.id)
        guard case let .raw(reopened)=working else{return XCTFail("RAW became JPEG")}
        XCTAssertEqual(reopened.sha256,doc.sha256)
        XCTAssertEqual(reopened.name,doc.name)
        try store.remove(project.id)
        XCTAssertTrue(FileManager.default.fileExists(atPath:reopened.url.path))
        XCTAssertEqual(SHA256.hash(data:try Data(contentsOf:reopened.url)).map{String(format:"%02x",$0)}.joined(),doc.sha256)
    }
}
