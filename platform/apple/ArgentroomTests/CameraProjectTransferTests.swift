// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
import CryptoKit
@testable import Argentroom

final class CameraProjectTransferTests:XCTestCase {
    func testGenuineAndroidProjectPreservesOriginalAndFullRecipeAcrossReopen()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let sourceData=try Data(contentsOf:fixture)
        let sha=SHA256.hash(data:sourceData).map{String(format:"%02x",$0)}.joined()
        XCTAssertEqual(sha,"a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7")
        let transfer=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(transfer.hash,"50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6")
        XCTAssertEqual(transfer.bytes,10_290_665)
        XCTAssertTrue(transfer.isRaw)
        let recipe=transfer.recipe
        XCTAssertEqual(recipe.film,"kodak_portra_400")
        XCTAssertEqual(recipe.paperID,"kodak_2383")
        XCTAssertEqual(recipe.filmEV,0.5);XCTAssertEqual(recipe.shadows,25);XCTAssertEqual(recipe.highlights,-15)
        XCTAssertEqual(recipe.halo,0.75);XCTAssertEqual(recipe.headroom,3)
        XCTAssertEqual(recipe.rawSettings.mode,.custom)
        XCTAssertEqual(recipe.rawSettings.temperature,4200)
        XCTAssertEqual(recipe.rawSettings.tint,1.15,accuracy:0.00001)
        let root=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer{try? FileManager.default.removeItem(at:root)}
        let store=StudioProjectStore(root:root)
        let working=try transfer.workingSource()
        let saved=try store.save(name:"Android",source:working,recipe:recipe,pixelCeiling:12_000_000,
            foreignManifest:transfer.manifest,compatibility:transfer.compatibility)
        let manifestFile=root.appendingPathComponent("records").appendingPathComponent(saved.id.uuidString+".camera-manifest")
        XCTAssertEqual(try Data(contentsOf:manifestFile),transfer.manifest)
        // New store object simulates a fresh launch and a separate original snapshot.
        let fresh=StudioProjectStore(root:root)
        let (first,opened)=try fresh.reopen(saved.id)
        XCTAssertEqual(first.recipe,recipe)
        guard case .raw(let raw)=opened else{return XCTFail("RAW became JPEG")}
        XCTAssertEqual(raw.sha256,transfer.hash)
        var edited=first.recipe;edited.filmEV=1
        let updated=try fresh.save(name:"Android 修订",source:opened,recipe:edited,pixelCeiling:12_000_000,updating:saved.id)
        XCTAssertEqual(updated.foreignRecipe,saved.foreignRecipe)
        XCTAssertEqual(try Data(contentsOf:manifestFile),transfer.manifest)
        XCTAssertEqual(try fresh.reopen(saved.id).0.recipe,edited)
        let untouched=try fresh.prepareOriginalAndroidPackage(saved.id)
        XCTAssertEqual(try Data(contentsOf:untouched.url),sourceData,
            "Copying the original foreign package after native edits restores the exact untouched container")
        // A separate native-adjusted derivative retains the original bytes
        // and can be opened as a genuine v1 portable project.
        var next=edited;next.shadows = -12;next.crop=NativeCrop(centerX:0.62,centerY:0.39,sizeX:0.35,sizeY:0.25)
        let derivative=try fresh.prepareDerivedAndroidPackage(saved.id,recipe:next,uprightWidth:4000,uprightHeight:3000)
        let reopenedDerivative=try CameraProjectTransfer.read(derivative.url)
        XCTAssertEqual(reopenedDerivative.hash,transfer.hash)
        XCTAssertEqual(reopenedDerivative.recipe.filmEV,next.filmEV)
        XCTAssertEqual(reopenedDerivative.recipe.shadows,next.shadows)
        XCTAssertEqual(reopenedDerivative.recipe.crop,next.crop)
        XCTAssertNotEqual(reopenedDerivative.manifest,transfer.manifest)
        let (parentManifest,parentCompatibility)=try XCTUnwrap(fresh.originalForeignManifestForNewVersion(saved.id))
        XCTAssertEqual(parentManifest,transfer.manifest)
        let independent=try fresh.save(name:"Native independent revision",source:opened,recipe:next,
            pixelCeiling:12_000_000,foreignManifest:parentManifest,compatibility:parentCompatibility)
        XCTAssertNotEqual(independent.id,saved.id)
        XCTAssertEqual(try fresh.reopen(independent.id).0.recipe,next)
        let independentOriginal=try fresh.prepareOriginalAndroidPackage(independent.id)
        XCTAssertEqual(try Data(contentsOf:independentOriginal.url),sourceData)
        var differentStock=next;differentStock.film="fujifilm_velvia_100"
        XCTAssertThrowsError(try fresh.prepareDerivedAndroidPackage(saved.id,recipe:differentStock,uprightWidth:4000,uprightHeight:3000))
        XCTAssertThrowsError(try fresh.prepareDerivedAndroidPackage(saved.id,recipe:recipe,uprightWidth:4000,uprightHeight:3000))
        XCTAssertEqual(try Data(contentsOf:manifestFile),transfer.manifest)
        XCTAssertEqual(try Data(contentsOf:untouched.url),sourceData)
        XCTAssertEqual(try Data(contentsOf:fixture),sourceData)
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:assets)
        let linear=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:first.recipe.rawSettings)
        XCTAssertEqual(linear.info.processed_bits,16)
        let originalEdit=try await renderer.renderRaw(linear,recipe:first.recipe)
        let rerender=try await renderer.renderRaw(linear,recipe:first.recipe)
        let changed=try await renderer.renderRaw(linear,recipe:edited)
        XCTAssertEqual(originalEdit.pixels,rerender.pixels)
        XCTAssertNotEqual(originalEdit.pixels,changed.pixels)
        XCTAssertFalse(try changed.jpeg().isEmpty)
    }
    func testTruncatedOrChangedPackageDoesNotReturnOriginal()throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let data=try Data(contentsOf:fixture)
        let dest=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer{try? FileManager.default.removeItem(at:dest)}
        try data.dropLast().write(to:dest)
        XCTAssertThrowsError(try CameraProjectTransfer.read(dest))
        var changed=data;changed[changed.count-80] ^= 1
        try changed.write(to:dest)
        XCTAssertThrowsError(try CameraProjectTransfer.read(dest))
        changed=data;changed.append(0)
        try changed.write(to:dest)
        XCTAssertThrowsError(try CameraProjectTransfer.read(dest))
    }
}
