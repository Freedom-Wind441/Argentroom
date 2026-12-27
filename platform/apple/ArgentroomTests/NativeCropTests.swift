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
    func testActualNativeOrthogonalRAWReferenceAndCrop()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let transfer=try CameraProjectTransfer.read(fixture)
        guard case .raw(let raw)=try transfer.workingSource()else{return XCTFail("not actual RAW")}
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:dir)
        var recipe=transfer.recipe
        recipe.creativeWhiteBalance=NativeCreativeWB(temperature:13,tint:-7)
        let linear=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:recipe.rawSettings)
        let original=try await renderer.reference(linear)
        let crop=NativeCrop(centerX:0.37,centerY:0.62,sizeX:0.48,sizeY:0.31)
        for turn in [0,90,180,270]{
            recipe.manualRotation=turn;recipe.crop=crop
            let expected=try original.turnedReference(turn)
            let full=try await renderer.reference(linear,rotation:turn)
            XCTAssertEqual(full.pixels,expected.pixels)
            let rect=try XCTUnwrap(crop.rect(width:full.width,height:full.height))
            let direct=try await renderer.reference(linear,crop:crop,rotation:turn)
            var extracted=Data()
            for y in 0..<Int(rect.height){
                let start=((Int(rect.minY)+y)*full.width+Int(rect.minX))*4
                extracted.append(full.pixels[start..<start+Int(rect.width)*4])
            }
            XCTAssertEqual(direct.pixels,extracted)
            let developed=try await renderer.renderRaw(linear,recipe:recipe)
            let owned=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:recipe.rawSettings)
            let consumed=try await renderer.renderRaw(owned,recipe:recipe,disposable:true)
            XCTAssertEqual(developed.pixels,consumed.pixels)
            XCTAssertEqual(developed.width,direct.width);XCTAssertEqual(developed.height,direct.height)
        }
        let retained=try await renderer.reference(linear)
        XCTAssertEqual(retained.pixels,original.pixels)
        XCTAssertEqual(raw.sha256,transfer.hash)
    }
    func testAndroidManifestNativeTurnAndCropRoundTrip()throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let transfer=try CameraProjectTransfer.read(fixture),before=try Data(contentsOf:fixture)
        var recipe=transfer.recipe;recipe.manualRotation=90
        let originalCrop=NativeCrop(centerX:0.37,centerY:0.62,sizeX:0.48,sizeY:0.31)
        recipe.crop=originalCrop.turnedClockwise()
        let changed=try CameraProjectTransfer.derivedManifest(transfer.manifest,current:recipe,
            uprightWidth:600,uprightHeight:800)
        let info=try CameraProjectTransfer.projection(changed)
        XCTAssertEqual(info.rotation,90);XCTAssertEqual(info.has_unmapped_geometry,0)
        let mapped=try CameraProjectTransfer.mappedRecipe(info)
        XCTAssertEqual(mapped.resolvedRotation,90);XCTAssertEqual(mapped.crop,recipe.crop)
        XCTAssertEqual(try CameraProjectTransfer.sourceIdentity(changed).0,transfer.hash)
        XCTAssertEqual(try Data(contentsOf:fixture),before)
        let old=try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(Recipe()))
        XCTAssertNil(old.manualRotation);XCTAssertEqual(old.resolvedRotation,0)
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(recipe)),recipe)
        var invalid=recipe;invalid.manualRotation=45
        XCTAssertThrowsError(try StudioLookStore.validate(invalid))
    }

}
