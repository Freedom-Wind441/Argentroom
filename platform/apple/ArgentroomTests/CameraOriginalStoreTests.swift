// An original's persistence is independent from camera hardware availability.
import XCTest
@testable import Argentroom

final class CameraOriginalStoreTests:XCTestCase{
    func testPreservesExactJPEGAndDoesNotOverwriteEarlierCapture() throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? FileManager.default.removeItem(at:root)}
        let first=try Raster.sampleChart().jpeg()
        let a=try CameraOriginalStore.preserve(first,source:.jpeg,directory:root)
        let b=try CameraOriginalStore.preserve(first,source:.jpeg,directory:root)
        XCTAssertNotEqual(a,b)
        XCTAssertEqual(a.pathExtension,"jpg")
        XCTAssertEqual(try Data(contentsOf:a),first)
        XCTAssertEqual(try Data(contentsOf:b),first)
        XCTAssertThrowsError(try CameraOriginalStore.preserve(first,source:.bayerRAW,directory:root))
        XCTAssertThrowsError(try CameraOriginalStore.preserve(Data(),source:.jpeg,directory:root))
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath:root.path).count,2)
    }
    func testActualIPhoneBayerDNGPreservedAndDeveloped() async throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? FileManager.default.removeItem(at:root)}
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone_xs",withExtension:"dng",subdirectory:"Fixtures"))
        let original=try Data(contentsOf:fixture)
        let saved=try CameraOriginalStore.preserve(original,source:.bayerRAW,directory:root)
        XCTAssertEqual(try Data(contentsOf:saved),original)
        let doc=try RawDocument.importFile(saved)
        XCTAssertEqual(doc.sha256,"50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6")
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:assets)
        let linear=try await engine.decodeRaw(doc,preview:true,pixelCeiling:2_000_000)
        XCTAssertEqual(linear.info.effective_bits,12)
        XCTAssertEqual(linear.info.processed_bits,16)
        XCTAssertEqual(linear.info.compression,7)
        let reference=try await engine.reference(linear)
        let developed=try await engine.renderRaw(linear,recipe:Recipe())
        XCTAssertNotEqual(reference.pixels,developed.pixels)
        XCTAssertEqual(reference.width,developed.width)
        XCTAssertEqual(reference.height,developed.height)
        XCTAssertEqual(try Data(contentsOf:saved),original)
    }
    func testContainerGuardDoesNotAcceptJPEGAsRAW(){
        let jpeg=Data([0xff,0xd8,0xff,0xe0])
        XCTAssertTrue(CameraSource.jpeg.matchesContainer(jpeg))
        XCTAssertFalse(CameraSource.bayerRAW.matchesContainer(jpeg))
        XCTAssertFalse(CameraSource.appleProRAW.matchesContainer(jpeg))
        XCTAssertEqual(CameraSource.appleProRAW.title,"ProRAW")
        XCTAssertTrue(CameraSource.appleProRAW.isRaw)
        XCTAssertTrue(CameraSource.bayerRAW.matchesContainer(Data([0x49,0x49,0x2a,0x00])))
        XCTAssertTrue(CameraSource.appleProRAW.matchesContainer(Data([0x49,0x49,0x2a,0x00])))
        XCTAssertFalse(CameraSource.jpeg.matchesContainer(Data([0x49,0x49,0x2a,0x00])))
    }
    func testRealProRAWOriginalAndCurrentPrecisionRoute()async throws{
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? FileManager.default.removeItem(at:root)}
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone12pro",withExtension:"dng",subdirectory:"Fixtures"))
        let original=try Data(contentsOf:fixture)
        let url=try CameraOriginalStore.preserve(original,source:.appleProRAW,directory:root)
        XCTAssertEqual(url.pathExtension,"dng");XCTAssertEqual(try Data(contentsOf:url),original)
        let doc=try RawDocument.importFile(url)
        XCTAssertEqual(doc.sha256,"e91e77a4533ed7cce551d83330676ea5c47dd5e55fb38adda7819366afdbdfc2")
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:assets)
        let decoded=try await engine.decodeRaw(doc,preview:true,pixelCeiling:500_000)
        XCTAssertEqual(decoded.info.stored_bits,12);XCTAssertEqual(decoded.info.linearization_distinct_values,1455)
        XCTAssertEqual(decoded.info.effective_bits,11);XCTAssertEqual(decoded.info.processed_bits,16)
        XCTAssertEqual(decoded.info.packing,7);XCTAssertEqual(decoded.info.pixel_layout,3)
        let raw=try await engine.reference(decoded)
        let calibrated=try await engine.decodeRaw(doc,preview:true,pixelCeiling:500_000,
            settings:RawImportSettings(mode:.calibratedDng))
        let untouched=try await engine.reference(calibrated)
        // Experimental dual-illuminant Bayer calibration does not apply to a fused linear DNG.
        XCTAssertEqual(raw.pixels,untouched.pixels)
        let developed=try await engine.renderRaw(decoded,recipe:Recipe())
        XCTAssertNotEqual(raw.pixels,developed.pixels)
        let full=try await engine.decodeRaw(doc,preview:false,pixelCeiling:3_000_000)
        XCTAssertEqual(full.info.width,3024);XCTAssertEqual(full.info.height,4032)
        XCTAssertEqual(full.info.half_size_requested,0)
        let final=try await engine.renderRaw(full,recipe:Recipe())
        XCTAssertLessThanOrEqual(final.width*final.height,3_000_000)
        XCTAssertFalse(try final.jpeg().isEmpty)
        XCTAssertEqual(try Data(contentsOf:url),original)
    }
}
