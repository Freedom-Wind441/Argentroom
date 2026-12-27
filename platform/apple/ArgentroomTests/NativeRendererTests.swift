// Argentroom Apple simulator tests exercising the actual spectral bridge.
import XCTest
@testable import Argentroom

final class NativeRendererTests: XCTestCase {
    func testBuiltBundleHasModernLaunchAndFilesExposure() throws{
        let info=try XCTUnwrap(Bundle.main.infoDictionary)
        XCTAssertEqual(info["UIFileSharingEnabled"] as? Bool,true)
        XCTAssertEqual(info["LSSupportsOpeningDocumentsInPlace"] as? Bool,true)
        XCTAssertEqual((info["UILaunchScreen"] as? [String:Any])?["UIColorName"] as? String,"LaunchBackground")
    }
    func testRealFilmPipelineAndEncodedExport() async throws {
        let directory = try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine = try NativeRenderer(directory: directory)
        let source = Raster.sampleChart()
        var recipe = Recipe();recipe.autoExposure=false;recipe.halo=0
        let slide = try await engine.render(source,recipe:recipe)
        recipe.film="kodak_portra_400"
        let negative = try await engine.render(source,recipe:recipe)
        XCTAssertEqual(slide.width,source.width)
        XCTAssertEqual(negative.height,source.height)
        XCTAssertNotEqual(slide.pixels,negative.pixels)
        XCTAssertNotEqual(source.pixels,slide.pixels)
        XCTAssertFalse(try negative.jpeg().isEmpty)
        let reduced=try Raster.decode(try negative.jpeg(),pixelCeiling:250_000,edgeCeiling:600)
        XCTAssertLessThanOrEqual(reduced.width*reduced.height,250_000)
        XCTAssertNotNil(reduced.image)
    }
}

extension NativeRendererTests {
    func testRealSonyRAWFullDecodeAndPrivateSnapshot() async throws {
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"sony_a7iii",withExtension:"arw",subdirectory:"Fixtures"))
        print("RAW_ACCEPTANCE stage=private-original-copy")
        let document=try RawDocument.importFile(fixture)
        XCTAssertEqual(document.sha256,"250784580ea527442c09004417bb0eead484f2bf3ee8f9121a776ac65bb50d0f")
        let directory=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:directory)
        print("RAW_ACCEPTANCE stage=real-native-proxy-decode")
        let proxy=try await engine.decodeRaw(document,preview:true,pixelCeiling:2_000_000)
        XCTAssertEqual(proxy.info.processed_bits,16)
        XCTAssertEqual(proxy.info.half_size_requested,1)
        XCTAssertEqual(proxy.info.decode_status,0)
        print("RAW_ACCEPTANCE stage=scene-linear-proxy-develop")
        let reference=try await engine.reference(proxy)
        var recipe=Recipe()
        let slide=try await engine.renderRaw(proxy,recipe:recipe)
        recipe.film="kodak_portra_400"
        let negative=try await engine.renderRaw(proxy,recipe:recipe)
        XCTAssertNotEqual(slide.pixels,negative.pixels)
        XCTAssertNotEqual(reference.pixels,negative.pixels)
        XCTAssertEqual(reference.width,negative.width)
        print("RAW_ACCEPTANCE stage=real-full-decode")
        let full=try await engine.decodeRaw(document,preview:false,pixelCeiling:3_000_000)
        XCTAssertEqual(full.info.width,6000);XCTAssertEqual(full.info.height,4000)
        XCTAssertEqual(full.info.half_size_requested,0)
        XCTAssertEqual(full.info.processed_bits,16)
        print("RAW_ACCEPTANCE stage=full-source-develop")
        let developed=try await engine.renderRaw(full,recipe:recipe)
        XCTAssertLessThanOrEqual(developed.width*developed.height,3_000_000)
        XCTAssertGreaterThan(developed.width,reference.width)
        let saved=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString+".jpg")
        defer{try? FileManager.default.removeItem(at:saved)}
        try developed.jpeg().write(to:saved)
        let reopened=try Raster.decode(Data(contentsOf:saved),pixelCeiling:3_000_000,edgeCeiling:9000)
        XCTAssertEqual(reopened.width,developed.width);XCTAssertEqual(reopened.height,developed.height)
        print("RAW_ACCEPTANCE stage=encoded-jpeg-verified width=\(reopened.width) height=\(reopened.height)")
    }
}


extension NativeRendererTests {
    func testGenuineProRAWCompandedLinearDevelopsWithHonestPrecision() async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone12pro",withExtension:"dng",subdirectory:"Fixtures"))
        let document=try RawDocument.importFile(fixture)
        XCTAssertEqual(document.sha256,"e91e77a4533ed7cce551d83330676ea5c47dd5e55fb38adda7819366afdbdfc2")
        let directory=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:directory)
        let proxy=try await engine.decodeRaw(document,preview:true,pixelCeiling:2_000_000)
        XCTAssertEqual(proxy.info.stored_bits,12)
        XCTAssertEqual(proxy.info.linearization_distinct_values,1455)
        XCTAssertEqual(proxy.info.linearized_maximum,65535)
        XCTAssertEqual(proxy.info.effective_bits,11)
        XCTAssertEqual(proxy.info.processed_bits,16)
        XCTAssertEqual(proxy.info.packing,7)
        XCTAssertEqual(proxy.info.pixel_layout,3)
        XCTAssertEqual(proxy.info.decode_status,0)
        let reference=try await engine.reference(proxy)
        let developed=try await engine.renderRaw(proxy,recipe:Recipe())
        XCTAssertNotEqual(reference.pixels,developed.pixels)
        let full=try await engine.decodeRaw(document,preview:false,pixelCeiling:3_000_000)
        XCTAssertEqual(full.info.width,3024);XCTAssertEqual(full.info.height,4032)
        XCTAssertEqual(full.info.half_size_requested,0)
        XCTAssertEqual(full.info.linearization_distinct_values,1455)
        let result=try await engine.renderRaw(full,recipe:Recipe())
        XCTAssertGreaterThan(result.height,developed.height)
        XCTAssertLessThanOrEqual(result.width*result.height,3_000_000)
        XCTAssertFalse(try result.jpeg().isEmpty)
    }
}
