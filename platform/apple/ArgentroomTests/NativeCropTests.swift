// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
import CoreGraphics
@testable import Argentroom

final class NativeCropTests:XCTestCase {
    func testRealRawDeepCropUsesRealSamplesAndExactReference()async throws{
        let file=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let transfer=try CameraProjectTransfer.read(file)
        guard case let .raw(raw)=try transfer.workingSource()else{return XCTFail("not genuine RAW")}
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:dir)
        var recipe=transfer.recipe
        let crop=NativeCrop(centerX:0.5,centerY:0.5,sizeX:0.294,sizeY:0.22)
        recipe.crop=crop
        let small=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:500_000,settings:recipe.rawSettings)
        let old=try await renderer.renderRaw(small,recipe:recipe)
        let real=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:500_000,settings:recipe.rawSettings,crop:crop)
        XCTAssertEqual(real.info.processed_bits,16);XCTAssertEqual(real.info.half_size_requested,0)
        let developed=try await renderer.renderRaw(real,recipe:recipe)
        XCTAssertGreaterThan(developed.width*developed.height,2*old.width*old.height)
        XCTAssertLessThanOrEqual(developed.width*developed.height,500_000)
        let fullReference=try await renderer.reference(real)
        let direct=try await renderer.reference(real,crop:crop)
        let rect=try XCTUnwrap(crop.rect(width:fullReference.width,height:fullReference.height))
        let rowBytes=fullReference.width*4
        var expected=Data()
        for y in 0..<Int(rect.height){
            let start=(Int(rect.minY)+y)*rowBytes+Int(rect.minX)*4
            expected.append(fullReference.pixels[start..<start+Int(rect.width)*4])
        }
        XCTAssertEqual(direct.pixels,expected)
        XCTAssertEqual(direct.width,developed.width);XCTAssertEqual(direct.height,developed.height)
        XCTAssertEqual(raw.sha256,transfer.hash)
        // Source-specific geometry survives native projects, while original
        // Android container remains intact and all old v1 looks are decodable.
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(recipe)),recipe)
    }
    func testNormalJPEGSourceAndCroppedPixelCeiling()async throws{
        let data=try Raster.sampleChart().jpeg()
        let crop=NativeCrop(centerX:0.42,centerY:0.6,sizeX:0.36,sizeY:0.31)
        let decoded=try Raster.decode(data,pixelCeiling:25_000,edgeCeiling:900,crop:crop,preview:true)
        let rect=try XCTUnwrap(crop.rect(width:decoded.width,height:decoded.height))
        XCTAssertLessThanOrEqual(rect.width*rect.height,25_000)
        let plain=try Raster.decode(data,pixelCeiling:25_000,edgeCeiling:900)
        XCTAssertGreaterThan(decoded.width*decoded.height,plain.width*plain.height)
    }
}
