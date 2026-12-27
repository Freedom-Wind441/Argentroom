// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
@testable import Argentroom

final class CameraArchiveTests:XCTestCase{
    private func workspace()throws->URL{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        try FileManager.default.createDirectory(at:root,withIntermediateDirectories:true)
        return root
    }
    private func roots(_ root:URL)->(URL,URL){(root.appendingPathComponent("originals"),root.appendingPathComponent("receipts"))}
    func testActualReturnedJPEGIsPreservedWithoutPretendingRAW() throws {
        let root=try workspace();defer{try? FileManager.default.removeItem(at:root)}
        let (originals,receipts)=roots(root),data=try Raster.sampleChart().jpeg()
        let entry=try CameraOriginalStore.archive(data,requested:.bayerRAW,providerRaw:false,directory:originals,receiptDirectory:receipts)
        let duplicate=try CameraOriginalStore.archive(data,requested:.bayerRAW,providerRaw:false,directory:originals,receiptDirectory:receipts)
        XCTAssertNotEqual(entry.id,duplicate.id);XCTAssertEqual(entry.url.pathExtension,"jpg")
        XCTAssertEqual(entry.container,.jpeg);XCTAssertEqual(entry.state,.sealed);XCTAssertEqual(entry.receipt?.requested,.bayerRAW)
        XCTAssertTrue(entry.receipt?.note?.contains("JPEG") == true)
        let listed=try CameraOriginalStore.list(directory:originals,receiptDirectory:receipts)
        XCTAssertEqual(listed.count,2);XCTAssertEqual(Set(listed.compactMap{$0.receipt?.sha256}).count,1)
        guard case .jpeg(let copied)=try CameraOriginalStore.open(entry,receiptDirectory:receipts)else{XCTFail("Camera JPEG must not enter RAW route");return}
        XCTAssertEqual(copied,data);XCTAssertEqual(try Data(contentsOf:duplicate.url),data)
    }
    func testRealRawSealedIdentityReopenedAndMutationRefused()throws{
        let root=try workspace();defer{try? FileManager.default.removeItem(at:root)}
        let (originals,receipts)=roots(root)
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone_xs",withExtension:"dng",subdirectory:"Fixtures"))
        let data=try Data(contentsOf:fixture)
        let entry=try CameraOriginalStore.archive(data,requested:.bayerRAW,providerRaw:true,directory:originals,receiptDirectory:receipts)
        XCTAssertEqual(entry.container,.rawContainer);XCTAssertEqual(entry.url.pathExtension,"dng")
        XCTAssertEqual(entry.receipt?.sha256,"50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6")
        let reopened=try XCTUnwrap(CameraOriginalStore.list(directory:originals,receiptDirectory:receipts).first)
        guard case .raw(let doc)=try CameraOriginalStore.open(reopened,receiptDirectory:receipts)else{XCTFail("Raw source must remain native");return}
        XCTAssertEqual(doc.sha256,entry.receipt?.sha256);XCTAssertEqual(try Data(contentsOf:doc.url),data)
        var changed=data;changed[changed.count-1]^=1;try changed.write(to:entry.url,options:.atomic)
        XCTAssertThrowsError(try CameraOriginalStore.open(reopened,receiptDirectory:receipts))
        XCTAssertEqual(try Data(contentsOf:entry.url),changed);XCTAssertEqual(try Data(contentsOf:doc.url),data)
        // The receipt must not silently be rehashed to the now altered file.
        XCTAssertEqual(try CameraOriginalStore.list(directory:originals,receiptDirectory:receipts).first?.receipt?.sha256,doc.sha256)
        try data.write(to:entry.url,options:.atomic)
        guard case .raw(let restored)=try CameraOriginalStore.open(reopened,receiptDirectory:receipts)else{XCTFail();return}
        XCTAssertEqual(restored.sha256,doc.sha256);XCTAssertEqual(try Data(contentsOf:fixture),data)
    }
    func testUnknownAndUnsealedRecoveryAreNeverPresentedAsVerifiedRaw()throws{
        let root=try workspace();defer{try? FileManager.default.removeItem(at:root)}
        let (originals,receipts)=roots(root),data=try Raster.sampleChart().jpeg()
        let unknown=Data([7,8,9,10,11])
        let archived=try CameraOriginalStore.archive(unknown,requested:.bayerRAW,providerRaw:true,directory:originals,receiptDirectory:receipts)
        XCTAssertEqual(archived.url.pathExtension,"bin");XCTAssertEqual(archived.container,.unknown);XCTAssertFalse(archived.canOpen)
        XCTAssertEqual(try Data(contentsOf:archived.url),unknown);XCTAssertThrowsError(try CameraOriginalStore.open(archived,receiptDirectory:receipts))
        let legacy=try CameraOriginalStore.preserve(data,source:.jpeg,directory:originals)
        let old=try XCTUnwrap(CameraOriginalStore.list(directory:originals,receiptDirectory:receipts).first{$0.url==legacy})
        XCTAssertEqual(old.state,.unsealed);XCTAssertNil(old.receipt)
        guard case .jpeg(let opened)=try CameraOriginalStore.open(old,receiptDirectory:receipts)else{XCTFail();return}
        XCTAssertEqual(opened,data)
        // A successful source write followed by an unavailable receipt store
        // must retain actual bytes, not silently drop the shot or bless it.
        let badReceipt=root.appendingPathComponent("receipt-is-file");try Data([1]).write(to:badReceipt)
        XCTAssertThrowsError(try CameraOriginalStore.archive(data,requested:.jpeg,providerRaw:false,directory:originals,receiptDirectory:badReceipt))
        let interrupted=try CameraOriginalStore.list(directory:originals,receiptDirectory:receipts).filter{$0.url != legacy && $0.url != archived.url}
        XCTAssertEqual(interrupted.count,1);XCTAssertEqual(interrupted.first?.state,.unsealed)
        XCTAssertEqual(try Data(contentsOf:XCTUnwrap(interrupted.first?.url)),data)
    }
    func testCorruptReceiptCannotSilentlyBecomeAnUnsealedValidOriginal()throws{
        let root=try workspace();defer{try? FileManager.default.removeItem(at:root)}
        let (originals,receipts)=roots(root),data=try Raster.sampleChart().jpeg()
        let entry=try CameraOriginalStore.archive(data,requested:.jpeg,providerRaw:false,directory:originals,receiptDirectory:receipts)
        let receipt=receipts.appendingPathComponent(entry.id.uuidString+".json")
        try Data([0,1,2]).write(to:receipt,options:.atomic)
        let listed=try XCTUnwrap(CameraOriginalStore.list(directory:originals,receiptDirectory:receipts).first)
        XCTAssertEqual(listed.state,.unavailable);XCTAssertFalse(listed.canOpen)
        XCTAssertThrowsError(try CameraOriginalStore.open(entry,receiptDirectory:receipts))
        XCTAssertEqual(try Data(contentsOf:entry.url),data)
    }
    @MainActor func testStudioActualCameraArchiveReopenKeepsCurrentPhotoWhenIdentityFails()async throws{
        let root=try workspace();defer{try? FileManager.default.removeItem(at:root)}
        let (originals,receipts)=roots(root),data=try Raster.sampleChart().jpeg()
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone_xs",withExtension:"dng",subdirectory:"Fixtures"))
        let raw=try Data(contentsOf:fixture)
        let first=try CameraOriginalStore.archive(data,requested:.bayerRAW,providerRaw:false,directory:originals,receiptDirectory:receipts)
        let next=try CameraOriginalStore.archive(raw,requested:.bayerRAW,providerRaw:true,directory:originals,receiptDirectory:receipts)
        let studio=StudioModel(cameraDirectory:originals,cameraReceiptDirectory:receipts)
        await studio.refreshCameraOriginals();XCTAssertEqual(studio.cameraOriginals.count,2)
        let firstOpened=await studio.openCameraOriginal(first);XCTAssertTrue(firstOpened);XCTAssertFalse(studio.isRaw)
        XCTAssertTrue(studio.sourceReceipt.contains("设备实际返回 JPEG"))
        let secondOpened=await studio.openCameraOriginal(next);XCTAssertTrue(secondOpened);XCTAssertTrue(studio.isRaw)
        XCTAssertTrue(studio.sourceReceipt.contains("50bc64ee8cfb"));XCTAssertTrue(studio.sourceReceipt.contains("16-bit"))
        let prior=studio.photoIdentity,recipe=studio.recipe,receipt=studio.sourceReceipt
        var changed=data;changed[changed.count-1]^=1;try changed.write(to:first.url,options:.atomic)
        let wrong=await studio.openCameraOriginal(first);XCTAssertFalse(wrong)
        XCTAssertEqual(studio.photoIdentity,prior);XCTAssertEqual(studio.recipe,recipe);XCTAssertEqual(studio.sourceReceipt,receipt);XCTAssertTrue(studio.isRaw)
        XCTAssertEqual(try Data(contentsOf:next.url),raw);XCTAssertEqual(try Data(contentsOf:first.url),changed)
    }
}
