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
    func testOfflineFieldNotesCoverEveryRealCatalogEntry()throws{
        let book=try XCTUnwrap(StockFieldNotes.load(bundle:.main))
        let catalogURL=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra/catalog.json"))
        let catalog=try JSONDecoder().decode(CatalogDocument.self,from:Data(contentsOf:catalogURL))
        XCTAssertEqual(Set(book.entries.keys),Set(catalog.stocks.keys))
        XCTAssertEqual(book.entries.count,138)
        XCTAssertEqual(book.sources.count,95)
        for id in catalog.stocks.keys{
            let note=try XCTUnwrap(book.note(id))
            XCTAssertFalse(note.entry.zh.isEmpty);XCTAssertFalse(note.entry.en.isEmpty)
            XCTAssertFalse(note.publication.title.isEmpty)
        }
        XCTAssertEqual(book.note("kodak_portra_160")?.entry.basis,"stock")
    }
    func testVerifiedOMSystemOrdinaryOriginals()async throws{
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:assets)
        let files=[
            ("om1","bf2eef6becc0851e48231617c3e2eac27a2cdb44c75b93035c561d837952c18b"),
            ("om1ii","d0fe58daf2f0bd749ecb18311e55408f0e7804de8e5e6580e815eae50d834cbd")]
        for (name,sha) in files{
            let url=try XCTUnwrap(Bundle(for:Self.self).url(forResource:name,withExtension:"orf",subdirectory:"Fixtures"))
            let doc=try RawDocument.importFile(url)
            XCTAssertEqual(doc.sha256,sha)
            let preview=try await engine.decodeRaw(doc,preview:true,pixelCeiling:500_000)
            XCTAssertEqual(preview.info.processed_bits,16)
            let rendered=try await engine.renderRaw(preview,recipe:Recipe())
            XCTAssertGreaterThan(rendered.width*rendered.height,100_000)
            let full=try await engine.decodeRaw(doc,preview:false,pixelCeiling:2_000_000)
            // The raw storage includes sensor margins (5220×3912). The
            // shared studio reports the actual active image, 5184×3888.
            XCTAssertEqual(Set([full.info.width,full.info.height]),Set([Int32(5184),Int32(3888)]))
            XCTAssertEqual(full.info.processed_bits,16)
            let result=try await engine.renderRaw(full,recipe:Recipe())
            XCTAssertLessThanOrEqual(result.width*result.height,2_000_000)
            XCTAssertGreaterThan(result.width*result.height,1_900_000)
        }
    }
    func testVerifiedCanonR8OrdinaryRAWAndCompact()async throws{
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:assets)
        let files=[
            ("canon_r8","7d5c6dbb11ff7e6ee58715d90a20f5d801e8b103f4711ff6ea329ceafcef254c"),
            ("canon_r8_compact","df33cf394573645ce03dea1b2e9f0b5cc2b7734e9e3391ee7114151414cf2812")]
        for (name,sha) in files{
            let url=try XCTUnwrap(Bundle(for:Self.self).url(forResource:name,withExtension:"cr3",subdirectory:"Fixtures"))
            let doc=try RawDocument.importFile(url)
            XCTAssertEqual(doc.sha256,sha)
            let preview=try await engine.decodeRaw(doc,preview:true,pixelCeiling:500_000)
            XCTAssertEqual(preview.info.effective_bits,14);XCTAssertEqual(preview.info.processed_bits,16)
            let full=try await engine.decodeRaw(doc,preview:false,pixelCeiling:2_000_000)
            XCTAssertEqual(Set([full.info.width,full.info.height]),Set([Int32(6000),Int32(4000)]))
            XCTAssertEqual(full.info.half_size_requested,0)
            XCTAssertEqual(full.info.effective_bits,14);XCTAssertEqual(full.info.processed_bits,16)
            let result=try await engine.renderRaw(full,recipe:Recipe())
            XCTAssertLessThanOrEqual(result.width*result.height,2_000_000)
            XCTAssertGreaterThan(result.width*result.height,1_900_000)
            let encoded=try result.jpeg()
            let reopened=try Raster.decode(encoded,pixelCeiling:2_000_000,edgeCeiling:9000)
            XCTAssertEqual(reopened.width,result.width);XCTAssertEqual(reopened.height,result.height)
            let independent=try RawDocument.importFile(url)
            XCTAssertEqual(independent.sha256,sha,"The independent ordinary camera original remains intact")
        }
    }
    func testDisplayHistogramCountsActualPreviewPixels()throws{
        let source=Raster(pixels:Data([0,0,0,255,255,255,255,255,255,0,0,255,0,255,0,255]),width:2,height:2)
        let h=try XCTUnwrap(source.displayHistogram())
        XCTAssertEqual(h.samples,4);XCTAssertEqual(h.nearBlack,1);XCTAssertEqual(h.nearWhite,1)
        XCTAssertEqual(h.anyHighChannel,3);XCTAssertEqual(h.red[63],2);XCTAssertEqual(h.green[63],2)
        XCTAssertEqual(h.blue[63],1);XCTAssertEqual(h.luma[0],1);XCTAssertEqual(h.luma[63],1)
        XCTAssertEqual(h.luma.reduce(0,+),4)
        XCTAssertEqual(source.displayHistogram(maxSamples:2)?.samples,2)
    }
    func testSystemJPEGFileMatchesMemoryAndReleasesPrivateFile() throws {
        let source=Raster.sampleChart()
        let memory=try source.jpeg()
        var output:EncodedJPEG?=try source.encodePrivateJPEG()
        let url=try XCTUnwrap(output?.url)
        let file=try Data(contentsOf:url)
        XCTAssertEqual(file,memory,"File destination must preserve the existing JPEG settings and bytes")
        XCTAssertEqual(output?.width,source.width)
        XCTAssertEqual(output?.height,source.height)
        XCTAssertEqual(output?.bytes,file.count)
        output=nil
        XCTAssertFalse(FileManager.default.fileExists(atPath:url.path))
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
        let direct=try developed.encodePrivateJPEG()
        XCTAssertEqual(try Data(contentsOf:direct.url),try developed.jpeg())
        try FileManager.default.copyItem(at:direct.url,to:saved)
        let reopened=try Raster.decode(Data(contentsOf:saved),pixelCeiling:3_000_000,edgeCeiling:9000)
        XCTAssertEqual(reopened.width,developed.width);XCTAssertEqual(reopened.height,developed.height)
        print("RAW_ACCEPTANCE stage=encoded-jpeg-verified width=\(reopened.width) height=\(reopened.height)")
    }
}


extension NativeRendererTests{
    func testPhysicalFilmEdgeFitsUprightPortraitAndOldLookRemainsValid()async throws{
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:assets)
        // Deliberately portrait with a different aspect from the 135 gate.
        var pixels=Data(repeating:255,count:96*128*4)
        for n in 0..<(96*128){ pixels[n*4]=UInt8(n%251) }
        let original=Raster(pixels:pixels,width:96,height:128)
        let recipe=Recipe()
        let before=try await engine.render(original,recipe:recipe)
        var framed=recipe;framed.frame=FilmFrame(format:.full35,fog:1.2,leaks:0.7)
        let film=try await engine.render(original,recipe:framed)
        XCTAssertGreaterThanOrEqual(film.width,96);XCTAssertGreaterThanOrEqual(film.height,128)
        XCTAssertGreaterThan(film.height,film.width)
        let after=try await engine.render(original,recipe:recipe)
        XCTAssertEqual(before.pixels,after.pixels)
        let old=try JSONEncoder().encode(recipe)
        let dictionary=try XCTUnwrap(JSONSerialization.jsonObject(with:old) as? [String:Any])
        XCTAssertNil(dictionary["frame"])
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:old),recipe)
        let saved=try JSONEncoder().encode(framed)
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:saved),framed)
    }
}


extension NativeRendererTests{
    func testNativeDisplayOwnershipSurvivesSubsequentRenderAndEngineDestruction()async throws{
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let source=Raster.sampleChart()
        func render()async throws->(Raster,Data){
            let engine=try NativeRenderer(directory:assets)
            let first=try await engine.render(source,recipe:Recipe())
            // Force an independently allocated reference before a second render.
            let snapshot=first.pixels.withUnsafeBytes { Data($0) }
            var changed=Recipe();changed.film="kodak_portra_400"
            let second=try await engine.render(source,recipe:changed)
            XCTAssertNotEqual(second.pixels,snapshot)
            return (first,snapshot)
        }
        let (retained,reference)=try await render()
        XCTAssertEqual(retained.pixels,reference)
        XCTAssertNotNil(retained.image)
        XCTAssertFalse(try retained.jpeg().isEmpty)
    }
}

extension NativeRendererTests {
    func testRawCalibrationUsesRealDecoderAndOldProjectsRemainAsShot()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"sony_a7iii",withExtension:"arw",subdirectory:"Fixtures"))
        let original=try RawDocument.importFile(fixture)
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let engine=try NativeRenderer(directory:dir)
        let base=try await engine.decodeRaw(original,preview:true,pixelCeiling:500_000)
        let reference=try await engine.reference(base)
        let custom=RawImportSettings(mode:.custom,temperature:3000,tint:1.3)
        let changed=try await engine.decodeRaw(original,preview:true,pixelCeiling:500_000,settings:custom)
        let changedReference=try await engine.reference(changed)
        XCTAssertEqual(reference.width,changedReference.width)
        XCTAssertNotEqual(reference.pixels,changedReference.pixels)
        XCTAssertEqual(changed.info.processed_bits,16)
        let calibrated=try await engine.decodeRaw(original,preview:true,pixelCeiling:500_000,
            settings:RawImportSettings(mode:.calibratedDng))
        let fallback=try await engine.reference(calibrated)
        // This is Sony ARW, not an eligible dual-illuminant Bayer DNG.
        XCTAssertEqual(reference.pixels,fallback.pixels)
        let reset=try await engine.decodeRaw(original,preview:true,pixelCeiling:500_000)
        let resetReference=try await engine.reference(reset)
        XCTAssertEqual(reference.pixels,resetReference.pixels)
        XCTAssertEqual(try RawDocument.importStoredFile(original.url,originalName:original.name).sha256,original.sha256)
        let legacy=try JSONEncoder().encode(Recipe())
        XCTAssertNil((try JSONSerialization.jsonObject(with:legacy) as? [String:Any])?["rawImport"])
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:legacy).rawSettings,.standard)
        var saved=Recipe();saved.rawImport=custom
        XCTAssertEqual(try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(saved)).rawSettings,custom)
        XCTAssertEqual(RawImportSettings(mode:.daylight,temperature:3000,tint:1.6).decodeKey,
            RawImportSettings(mode:.daylight))
        saved.rawImport=RawImportSettings(mode:.custom,temperature:15000,tint:1)
        XCTAssertThrowsError(try StudioLookStore.validate(saved))
    }
}
