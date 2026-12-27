// Argentroom Apple simulator tests exercising the actual spectral bridge.
import XCTest
@testable import Argentroom

final class NativeRendererTests: XCTestCase {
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
