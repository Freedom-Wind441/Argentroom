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
        XCTAssertTrue(recipe.highlightExpansionEnabled,"Android's actual physical print flag is now represented")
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
        var differentStock=next;differentStock.film="fujifilm_velvia_100";differentStock.outputRoute = .directScan
        differentStock.printHighlightExpansion=nil // pre-EDR native stored look
        XCTAssertThrowsError(try fresh.prepareDerivedAndroidPackage(saved.id,recipe:differentStock,uprightWidth:4000,uprightHeight:3000))
        differentStock.printHighlightExpansion=true
        let confirmed=try fresh.prepareDerivedAndroidPackage(saved.id,recipe:differentStock,uprightWidth:4000,uprightHeight:3000)
        XCTAssertTrue(try CameraProjectTransfer.read(confirmed.url).recipe.highlightExpansionEnabled)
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
    func testActualAndroidStandardMaterialAndFrameDerivativeContracts()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-standard-materials",
            withExtension:"argentroom",subdirectory:"Fixtures"))
        let originalBytes=try Data(contentsOf:fixture)
        func sha(_ data:Data)->String{SHA256.hash(data:data).map{String(format:"%02x",$0)}.joined()}
        XCTAssertEqual(sha(originalBytes),"b127ea35d3cf135cb046c83688b69d9627f9fe1b047963ac16de789f4abf08c6")
        let parent=try CameraProjectTransfer.read(fixture)
        let base=parent.recipe
        XCTAssertEqual(base.film,"kodak_portra_400");XCTAssertEqual(base.paperID,"kodak_2383")
        func derived(_ p:CameraProjectTransfer,_ target:Recipe,_ expected:String)throws->CameraProjectTransfer{
            let changed=try CameraProjectTransfer.derivedManifest(p.manifest,current:target,uprightWidth:4032,uprightHeight:3024)
            let package=try OriginalCameraPackage.make(manifest:changed,source:p.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:package.url)),expected,"Exact Android importer-validated native writer artifact")
            let reopened=try CameraProjectTransfer.read(package.url)
            XCTAssertEqual(reopened.hash,parent.hash)
            XCTAssertEqual(reopened.recipe.filmEV,base.filmEV)
            XCTAssertEqual(reopened.recipe.rawSettings,base.rawSettings)
            XCTAssertEqual(reopened.recipe.film,target.film)
            return reopened
        }
        var slide=base;slide.film="fujifilm_velvia_100";slide.paperID="";slide.outputRoute = .directScan
        let slideProject=try derived(parent,slide,"a73f1cf3ca7b144a6b3043f612ae4132a3e4b4f8827f5207dafe964526d0521b")
        var paper=base;paper.paperID="kodak_portra_endura"
        let paperProject=try derived(parent,paper,"069de3db19ff19e663d25571a8bf1f8689dd4de99583138a8a5d5c306303d4e8")
        var negative=base;negative.film="kodak_vision3_500t";negative.paperID="fujifilm_crystal_archive_typeii"
        let negProject=try derived(parent,negative,"6237f2424cf4c5c99938318f5e9e5a97e78ece49a45c2ee55fef40633a50d664")
        var silver=base;silver.film="kodak_tri_x_400";silver.paperID=""
        let silverProject=try derived(parent,silver,"be37bb14864265ed9093bef3e0f2c47f5c736b66eaede23f35b5a6a1fe49daec")
        XCTAssertEqual(silverProject.recipe.paperID,"ilford_multigrade_iv_rc")
        var edge=base;edge.frame=FilmFrame(format:.medium645,fog:0.6,leaks:0.35)
        let framed=try derived(parent,edge,"17223eb1761859e37688bfe228de1da00250c5d17ed18a72993e867b0c67517c")
        XCTAssertEqual(framed.recipe.frame,edge.frame)
        let off=try derived(framed,base,"89139812bafa1f5ffe52b041d5726949d01f1ac0693e84b776b3331a7d0242d1")
        XCTAssertNil(off.recipe.frame)
        var back=paper;back.paperID=""
        let backProject=try derived(slideProject,back,"069de3db19ff19e663d25571a8bf1f8689dd4de99583138a8a5d5c306303d4e8")
        XCTAssertEqual(backProject.recipe,paperProject.recipe)
        var invalid=silver;invalid.paperID="kodak_2383"
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(parent.manifest,current:invalid,uprightWidth:4032,uprightHeight:3024))
        // The actual shared optical engine must produce different images
        // for real stock/paper alternatives and exact recovery on frame off.
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:assets)
        guard case .raw(let document)=try parent.workingSource()else{return XCTFail("Original became JPEG")}
        let decoded=try await renderer.decodeRaw(document,preview:true,pixelCeiling:240_000,settings:base.rawSettings)
        let original=try await renderer.renderRaw(decoded,recipe:base)
        for variant in [slideProject,negProject,silverProject,paperProject,framed]{
            let rendered=try await renderer.renderRaw(decoded,recipe:variant.recipe)
            XCTAssertNotEqual(rendered.pixels,original.pixels)
            if variant.recipe.frame != nil{XCTAssertGreaterThan(rendered.width*rendered.height,original.width*original.height)}
        }
        let restored=try await renderer.renderRaw(decoded,recipe:off.recipe)
        XCTAssertEqual(restored.pixels,original.pixels)
        XCTAssertEqual(try Data(contentsOf:fixture),originalBytes)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

    func testActualPrintHighlightExpansionPreservesLegacyAndForeignRecipes()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let standard=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-standard-materials",withExtension:"argentroom",subdirectory:"Fixtures"))
        let a=try CameraProjectTransfer.read(fixture),b=try CameraProjectTransfer.read(standard)
        XCTAssertEqual(a.recipe.printHighlightExpansion,true);XCTAssertEqual(b.recipe.printHighlightExpansion,false)
        let legacyData=try JSONEncoder().encode(Recipe())
        let legacy=try JSONDecoder().decode(Recipe.self,from:legacyData)
        XCTAssertNil(legacy.printHighlightExpansion);XCTAssertFalse(legacy.highlightExpansionEnabled)
        func check(_ parent:CameraProjectTransfer,_ recipe:Recipe,_ expected:String)throws->CameraProjectTransfer{
            let doc=try CameraProjectTransfer.derivedManifest(parent.manifest,current:recipe,uprightWidth:4032,uprightHeight:3024)
            let package=try OriginalCameraPackage.make(manifest:doc,source:parent.source,derived:true)
            let sha=SHA256.hash(data:try Data(contentsOf:package.url)).map{String(format:"%02x",$0)}.joined()
            XCTAssertEqual(sha,expected)
            let next=try CameraProjectTransfer.read(package.url)
            XCTAssertEqual(next.hash,a.hash)
            XCTAssertEqual(next.recipe.highlightExpansionEnabled,recipe.highlightExpansionEnabled)
            return next
        }
        var off=a.recipe;off.printHighlightExpansion=false
        let offProject=try check(a,off,"7cecb73eff58288ea5e145c76fbac2fe2246732fc6898e7eecb75a0a0d782ffd")
        var on=b.recipe;on.printHighlightExpansion=true
        _ = try check(b,on,"10bc7e0dd27550adc9b0a98a23e040c22898158d214ec0a76cd7b867e508b793")
        var switchStock=a.recipe;switchStock.film="kodak_vision3_500t";switchStock.paperID=""
        _ = try check(a,switchStock,"b1c15aacc618d6b72e31ce010f50b5ce622241fb35c70d59f59e1fc9b3495934")
        var enableAndSwitch=b.recipe;enableAndSwitch.paperID="kodak_portra_endura";enableAndSwitch.printHighlightExpansion=true
        _ = try check(b,enableAndSwitch,"e14f3ea65370720b3083cadb94ca36e08c0721580c1f1a14d5c13982316dee16")
        var explicitLegacy=switchStock;explicitLegacy.printHighlightExpansion=nil
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(a.manifest,current:explicitLegacy,uprightWidth:4032,uprightHeight:3024))
        // Real native RAW and paper are the inputs. Toggling optical EDR
        // changes the actual output, but not the source or projection.
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:assets)
        guard case .raw(let raw)=try a.workingSource()else{return XCTFail("DNG became JPEG")}
        let decoded=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:240_000,settings:a.recipe.rawSettings)
        let first=try await renderer.renderRaw(decoded,recipe:a.recipe)
        let disabled=try await renderer.renderRaw(decoded,recipe:offProject.recipe)
        let repeatOn=try await renderer.renderRaw(decoded,recipe:a.recipe)
        XCTAssertNotEqual(first.pixels,disabled.pixels);XCTAssertEqual(first.pixels,repeatOn.pixels)
        XCTAssertEqual(first.width,disabled.width);XCTAssertEqual(first.height,disabled.height)
        XCTAssertEqual(raw.sha256,a.hash)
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
    func testActualNativeScanAndDIDerivatives()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let sourceData=try Data(contentsOf:fixture)
        let parent=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(parent.recipe.outputRoute,.paperPrint)
        XCTAssertTrue(parent.recipe.highlightExpansionEnabled)
        func sha(_ b:Data)->String{SHA256.hash(data:b).map{String(format:"%02x",$0)}.joined()}
        func derive(_ p:CameraProjectTransfer,_ r:Recipe,_ hash:String)throws->CameraProjectTransfer{
            let m=try CameraProjectTransfer.derivedManifest(p.manifest,current:r,uprightWidth:4032,uprightHeight:3024)
            let pkg=try OriginalCameraPackage.make(manifest:m,source:p.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:pkg.url)),hash)
            let next=try CameraProjectTransfer.read(pkg.url)
            XCTAssertEqual(next.hash,parent.hash)
            XCTAssertEqual(next.recipe.resolvedRoute,r.resolvedRoute)
            XCTAssertEqual(next.recipe.digitalBlueCompensation,r.digitalBlueCompensation)
            XCTAssertTrue(next.recipe.highlightExpansionEnabled)
            return next
        }
        var scan=parent.recipe;scan.outputRoute = .directScan
        let scanned=try derive(parent,scan,"d1cc893bbab8ca42e716105d09802d2cda6819cddc5b580f73f2227fb5a75d50")
        var di=parent.recipe;di.outputRoute = .digitalIntermediate
        let intermediate=try derive(parent,di,"e4239b99501c95637b6db637d419bccedcb356062cabac509ad091b63ed15cf3")
        var blue=intermediate.recipe;blue.digitalBlueCompensation=true
        let compensated=try derive(intermediate,blue,"7012dd75e163116cfa2a45f756e2046ca6579edba483f9f76caa5ed73d0c6f40")
        var frame=intermediate.recipe;frame.frame=FilmFrame(format:.full35,fog:0.5,leaks:0)
        frame.crop=NativeCrop(centerX:0.5,centerY:0.5,sizeX:0.55,sizeY:0.4)
        let framed=try derive(intermediate,frame,"7b4b414a06d9f32f7fd43b55e98154252a00680144d8bb880e90627959ab9223")
        var stock=compensated.recipe;stock.film="kodak_vision3_500t";stock.paperID=""
        _ = try derive(compensated,stock,"22b2139fea89bb83e496a4339c7ca0f462d8c06adc7b16640e891b5d685147d6")
        var positive=compensated.recipe;positive.film="fujifilm_velvia_100";positive.paperID="";positive.outputRoute = .directScan
        let slide=try derive(compensated,positive,"18d1d320f2c4e47bb5dfe38e2520dd5e842d0357c3376e223cd86bc515f341a3")
        var negative=slide.recipe;negative.film="kodak_portra_400";negative.paperID="";negative.outputRoute = .paperPrint
        _ = try derive(slide,negative,"dbd4d1ecbc99f1dbe266f272c4cc8804004a1a97a4436827902da1a0eadc5161")
        var physical=compensated.recipe;physical.outputRoute = .paperPrint
        _ = try derive(compensated,physical,"cc0c0ef47ea8c8d62d985259fd73c7c92f6984ea8135cc126a925ad555491512")
        var wrong=intermediate.recipe;wrong.outputRoute=nil;wrong.paperEV=1
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(intermediate.manifest,current:wrong,uprightWidth:4032,uprightHeight:3024))
        var bad=slide.recipe;bad.outputRoute = .digitalIntermediate
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(slide.manifest,current:bad,uprightWidth:4032,uprightHeight:3024))
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:assets)
        guard case .raw(let raw)=try parent.workingSource()else{return XCTFail("DNG became JPEG")}
        let linear=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        XCTAssertEqual(linear.info.processed_bits,16)
        let paper=try await renderer.renderRaw(linear,recipe:parent.recipe)
        let direct=try await renderer.renderRaw(linear,recipe:scanned.recipe)
        let digital=try await renderer.renderRaw(linear,recipe:intermediate.recipe)
        let corrected=try await renderer.renderRaw(linear,recipe:compensated.recipe)
        XCTAssertNotEqual(paper.pixels,direct.pixels);XCTAssertNotEqual(direct.pixels,digital.pixels)
        XCTAssertNotEqual(digital.pixels,corrected.pixels)
        var noEDR=intermediate.recipe;noEDR.printHighlightExpansion=false
        let directNoEDR=try await renderer.renderRaw(linear,recipe:noEDR)
        XCTAssertEqual(digital.pixels,directNoEDR.pixels)
        let rebate=try await renderer.renderRaw(linear,recipe:framed.recipe)
        var frameScan=framed.recipe;frameScan.outputRoute = .directScan
        let rebateScan=try await renderer.renderRaw(linear,recipe:frameScan)
        XCTAssertEqual(rebate.width,rebateScan.width);XCTAssertEqual(rebate.height,rebateScan.height)
        XCTAssertNotEqual(rebate.pixels,rebateScan.pixels)
        var legacy=parent.recipe;legacy.outputRoute=nil
        let old=try await renderer.renderRaw(linear,recipe:legacy)
        XCTAssertEqual(old.pixels,paper.pixels)
        XCTAssertEqual(try Data(contentsOf:fixture),sourceData)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

    func testActualCreativeGradeDerivativesAndNativeRender()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let sourceData=try Data(contentsOf:fixture)
        let parent=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(parent.recipe.displayGrade,NativeDisplayGrade())
        let legacy=try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(Recipe()))
        XCTAssertNil(legacy.displayGrade);XCTAssertTrue(legacy.resolvedDisplayGrade.neutral)
        func sha(_ b:Data)->String{SHA256.hash(data:b).map{String(format:"%02x",$0)}.joined()}
        func derive(_ p:CameraProjectTransfer,_ r:Recipe,_ hash:String)throws->CameraProjectTransfer{
            let m=try CameraProjectTransfer.derivedManifest(p.manifest,current:r,uprightWidth:4032,uprightHeight:3024)
            let pkg=try OriginalCameraPackage.make(manifest:m,source:p.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:pkg.url)),hash)
            let next=try CameraProjectTransfer.read(pkg.url)
            XCTAssertEqual(next.hash,parent.hash)
            XCTAssertEqual(next.recipe.displayGrade,r.displayGrade)
            return next
        }
        var mixed=parent.recipe;mixed.displayGrade=NativeDisplayGrade(saturation:28,vibrance:-19,gamut:53)
        let first=try derive(parent,mixed,"a323039dd249c3dc5bbe338112b5f1ad387b598d63d09ec9bb8156387125d6fa")
        var muted=first.recipe;muted.displayGrade=NativeDisplayGrade(saturation:-45,vibrance:32,gamut:18)
        let second=try derive(first,muted,"5787c79dc5cc7c3185623feea1decf2cad5e3a4c3309dd804b0e7a7542056bfe")
        var neutral=first.recipe;neutral.displayGrade=NativeDisplayGrade()
        let reset=try derive(first,neutral,"a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7")
        var other=first.recipe;other.shadows = -12
        _ = try derive(first,other,"b15bd9c4b26a4c7298f7642bb0814f9fb764c5993332b5462f243f30796b33c1")
        var old=first.recipe;old.displayGrade=nil;old.shadows = -12
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(first.manifest,current:old,uprightWidth:4032,uprightHeight:3024))
        guard case .raw(let raw)=try parent.workingSource()else{return XCTFail("DNG became JPEG")}
        let assets=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:assets)
        let linear=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        let base=try await renderer.renderRaw(linear,recipe:parent.recipe)
        let color=try await renderer.renderRaw(linear,recipe:first.recipe)
        let soft=try await renderer.renderRaw(linear,recipe:second.recipe)
        let restored=try await renderer.renderRaw(linear,recipe:reset.recipe)
        XCTAssertNotEqual(base.pixels,color.pixels);XCTAssertNotEqual(color.pixels,soft.pixels)
        XCTAssertEqual(base.pixels,restored.pixels)
        XCTAssertEqual(try Data(contentsOf:fixture),sourceData)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

    func testActualCreativeWhiteBalanceProjectRoundTripAndRealRAW() async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let sourceData=try Data(contentsOf:fixture)
        let parent=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(parent.recipe.creativeWhiteBalance,NativeCreativeWB())
        XCTAssertNil(try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(Recipe())).creativeWhiteBalance)
        func sha(_ b:Data)->String{SHA256.hash(data:b).map{String(format:"%02x",$0)}.joined()}
        func derive(_ p:CameraProjectTransfer,_ r:Recipe,_ hash:String)throws->CameraProjectTransfer{
            let m=try CameraProjectTransfer.derivedManifest(p.manifest,current:r,uprightWidth:4032,uprightHeight:3024)
            let pkg=try OriginalCameraPackage.make(manifest:m,source:p.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:pkg.url)),hash)
            let next=try CameraProjectTransfer.read(pkg.url)
            XCTAssertEqual(next.hash,parent.hash)
            XCTAssertEqual(next.recipe.creativeWhiteBalance,r.creativeWhiteBalance)
            XCTAssertEqual(next.recipe.rawSettings,parent.recipe.rawSettings)
            return next
        }
        var warm=parent.recipe;warm.creativeWhiteBalance=NativeCreativeWB(temperature:35,tint:-20)
        let first=try derive(parent,warm,"03d2d312810de069f6edb00510c7cf0ea4b24190a350a697840c553812238725")
        var cold=first.recipe;cold.creativeWhiteBalance=NativeCreativeWB(temperature:-35,tint:20)
        let second=try derive(first,cold,"2cf2f35fa56687e72eb43b731aa4092196d0f735d153ffe4971813f7edda6c47")
        var zero=first.recipe;zero.creativeWhiteBalance=NativeCreativeWB()
        let reset=try derive(first,zero,"a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7")
        var other=first.recipe;other.shadows = -12
        _ = try derive(first,other,"d260fe4b682c0e1d0a09c55f25e85f1b434024984ef97df8ad8e3f50b55f6ec1")
        var old=first.recipe;old.creativeWhiteBalance=nil;old.shadows = -12
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(first.manifest,current:old,uprightWidth:4032,uprightHeight:3024))
        guard case .raw(let raw)=try parent.workingSource()else{return XCTFail("DNG became JPEG")}
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:dir)
        let linear=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        let ref=try await renderer.reference(linear)
        let before=try await renderer.renderRaw(linear,recipe:parent.recipe)
        let a=try await renderer.renderRaw(linear,recipe:first.recipe)
        let b=try await renderer.renderRaw(linear,recipe:second.recipe)
        let restored=try await renderer.renderRaw(linear,recipe:reset.recipe)
        let afterRef=try await renderer.reference(linear)
        XCTAssertNotEqual(a.pixels,b.pixels);XCTAssertNotEqual(a.pixels,before.pixels)
        XCTAssertEqual(restored.pixels,before.pixels);XCTAssertEqual(ref.pixels,afterRef.pixels)
        let dedicated=try await renderer.decodeRaw(raw,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        try await renderer.prepareCreative(dedicated,recipe:first.recipe)
        try await renderer.prepareCreative(dedicated,recipe:first.recipe)
        let prepared=try await renderer.renderRaw(dedicated,recipe:first.recipe)
        XCTAssertEqual(prepared.pixels,a.pixels)
        do{_ = try await renderer.reference(dedicated);XCTFail("prepared RAW used as original")}catch{}
        let once=try await renderer.renderRaw(dedicated,recipe:first.recipe,disposable:true)
        XCTAssertEqual(once.pixels,a.pixels)
        do{_ = try await renderer.renderRaw(dedicated,recipe:first.recipe);XCTFail("consumed RAW used again")}catch{}
        XCTAssertEqual(try Data(contentsOf:fixture),sourceData)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

    func testActualNativeToneCurveDerivativesAndNativeRender()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let original=try Data(contentsOf:fixture),parent=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(parent.recipe.toneCurve,NativeToneCurve())
        let legacy=try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(Recipe()))
        XCTAssertNil(legacy.toneCurve)
        func sha(_ b:Data)->String{SHA256.hash(data:b).map{String(format:"%02x",$0)}.joined()}
        func derive(_ source:CameraProjectTransfer,_ recipe:Recipe,_ hash:String)throws->CameraProjectTransfer{
            let manifest=try CameraProjectTransfer.derivedManifest(source.manifest,current:recipe,uprightWidth:4032,uprightHeight:3024)
            let pkg=try OriginalCameraPackage.make(manifest:manifest,source:source.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:pkg.url)),hash)
            let next=try CameraProjectTransfer.read(pkg.url)
            XCTAssertEqual(parent.hash,next.hash);XCTAssertEqual(next.recipe.toneCurve,recipe.toneCurve)
            XCTAssertEqual(next.recipe.rawSettings,parent.recipe.rawSettings)
            return next
        }
        let x:[Double]=[0,0.3,0.7,1]
        func points(_ y:[Double])->[NativeCurvePoint]{zip(x,y).map{NativeCurvePoint(x:$0.0,y:$0.1)}}
        var raw=NativeToneCurve();raw.active=true;raw.contrast=35.5
        raw.master=points([0.04,0.17,0.81,0.98]);raw.red=points([0,0.36,0.66,1])
        raw.green=points([0.02,0.27,0.74,0.97]);raw.blue=points([0,0.2,0.8,1])
        let c=try XCTUnwrap(NativeToneCurve(native:try XCTUnwrap(raw.native())))
        var mixed=parent.recipe;mixed.toneCurve=c;mixed.displayGrade=NativeDisplayGrade(saturation:28)
        let first=try derive(parent,mixed,"4e8dc30a3bc92adc14abaaf98a997ddff42432dd2d4610a395c3adbe3b3591ec")
        var dormant=first.recipe;dormant.toneCurve?.active=false
        let paused=try derive(first,dormant,"0944883fd3e1775a0d0560ec608ec062442a5f9d49d644230c5781dbc0812e06")
        var neutral=first.recipe;neutral.toneCurve=NativeToneCurve()
        let reset=try derive(first,neutral,"3a99f5ea758111bf4a5fba0d9990035d9bde4ee1592d23b42d98d68e9e88800c")
        var other=first.recipe;other.shadows = -12
        _=try derive(first,other,"e1344991d0fccbcffeacefa6ce5af0683db0f233bfcfaad84eaf91139c79770c")
        var old=first.recipe;old.toneCurve=nil;old.shadows = -12
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(first.manifest,current:old,uprightWidth:4032,uprightHeight:3024))
        var invalid=c;invalid.red=[NativeCurvePoint(x:0.7,y:0.4),NativeCurvePoint(x:0.3,y:0.8)]
        XCTAssertFalse(invalid.valid);XCTAssertTrue(c.valid)
        XCTAssertNotEqual(c.samples(.master),c.samples(.master,composed:true))
        XCTAssertEqual(paused.recipe.resolvedToneCurve.samples(.master,composed:true),NativeToneCurve().samples(.master))
        guard case .raw(let rawSource)=try parent.workingSource()else{return XCTFail("DNG became JPEG")}
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:dir)
        let linear=try await renderer.decodeRaw(rawSource,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        let active=try await renderer.renderRaw(linear,recipe:first.recipe)
        let inactive=try await renderer.renderRaw(linear,recipe:paused.recipe)
        let zero=try await renderer.renderRaw(linear,recipe:reset.recipe)
        XCTAssertNotEqual(active.pixels,inactive.pixels);XCTAssertEqual(inactive.pixels,zero.pixels)
        var legacyEquivalent=reset.recipe;legacyEquivalent.toneCurve=nil
        let prior=try await renderer.renderRaw(linear,recipe:legacyEquivalent)
        XCTAssertEqual(prior.pixels,zero.pixels)
        XCTAssertEqual(try Data(contentsOf:fixture),original)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

    func testActualNativeDiscreteDevelopmentDerivatives()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"android-actual-cc0",withExtension:"argentroom",subdirectory:"Fixtures"))
        let original=try Data(contentsOf:fixture),parent=try CameraProjectTransfer.read(fixture)
        XCTAssertEqual(parent.recipe.development,NativeDevelopment())
        XCTAssertNil(try JSONDecoder().decode(Recipe.self,from:JSONEncoder().encode(Recipe())).development)
        func sha(_ b:Data)->String{SHA256.hash(data:b).map{String(format:"%02x",$0)}.joined()}
        func derive(_ source:CameraProjectTransfer,_ recipe:Recipe,_ hash:String)throws->CameraProjectTransfer{
            let m=try CameraProjectTransfer.derivedManifest(source.manifest,current:recipe,uprightWidth:4032,uprightHeight:3024)
            let package=try OriginalCameraPackage.make(manifest:m,source:source.source,derived:true)
            XCTAssertEqual(sha(try Data(contentsOf:package.url)),hash)
            let next=try CameraProjectTransfer.read(package.url)
            XCTAssertEqual(next.hash,parent.hash);XCTAssertEqual(next.recipe.development,recipe.development)
            XCTAssertEqual(next.recipe.rawSettings,parent.recipe.rawSettings)
            return next
        }
        var lab=parent.recipe;lab.film="lab_double_x";lab.paperID="lab_print_2302"
        XCTAssertTrue(lab.developmentAvailable(.film));XCTAssertTrue(lab.developmentAvailable(.printFilm))
        XCTAssertEqual(NativeDevelopmentFamily.film.choices,[240,300,390,540,720])
        XCTAssertEqual(NativeDevelopmentFamily.printFilm.choices,[120,210,300,420,540])
        XCTAssertNil(NativeDevelopmentFamily.film.stored(241))
        let base=try derive(parent,lab,"1923b7139d8eb63380ee1da471de3c0d22e662ad74f6cbaf6a7f9a300220f0bf")
        var short=base.recipe;short.development=NativeDevelopment(filmSeconds:240,printSeconds:120)
        let shortProject=try derive(base,short,"4e47d10fd0a376801b0d17ff4f9171f9aa6766e20f58e17fae96fcc869130f5f")
        var long=shortProject.recipe;long.development=NativeDevelopment(filmSeconds:720,printSeconds:540)
        let longProject=try derive(shortProject,long,"6fcc466fe5a692107ec7aef9327b2ad0120d764088113da2e765375ce1fb0eb0")
        var standard=shortProject.recipe;standard.development=NativeDevelopment()
        let reset=try derive(shortProject,standard,"ed91eec8cd11531fbb664feac06a1784388cc50410b0ccc3d9d6d52de44262ad")
        var printing=base.recipe;printing.development=NativeDevelopment(filmSeconds:0,printSeconds:210)
        _=try derive(base,printing,"de43ca73f107262ba991c4de4151ba5798b02ab687701b9a42d1a92ffc03c855")
        var di=shortProject.recipe;di.outputRoute = .digitalIntermediate
        XCTAssertTrue(di.developmentAvailable(.film));XCTAssertFalse(di.developmentAvailable(.printFilm))
        let diProject=try derive(shortProject,di,"23523cb40d04150c1ec2bd9ba858cfc0f6fd9757fd8096c48fd767fc270f9107")
        var dormant=shortProject.recipe;dormant.film=parent.recipe.film;dormant.paperID=parent.recipe.paperID
        XCTAssertFalse(dormant.developmentAvailable(.film));XCTAssertFalse(dormant.developmentAvailable(.printFilm))
        let off=try derive(shortProject,dormant,"ff21703951e20de2b021be64e7d11789523cc66a118578a5c34e3e854ef4d662")
        var reactivate=off.recipe;reactivate.film=lab.film;reactivate.paperID=lab.paperID
        _=try derive(off,reactivate,"4e47d10fd0a376801b0d17ff4f9171f9aa6766e20f58e17fae96fcc869130f5f")
        var legacy=shortProject.recipe;legacy.development=nil;legacy.shadows = -12
        XCTAssertThrowsError(try CameraProjectTransfer.derivedManifest(shortProject.manifest,current:legacy,uprightWidth:4032,uprightHeight:3024))
        var malformed=shortProject.recipe;malformed.development=NativeDevelopment(filmSeconds:241,printSeconds:120)
        XCTAssertThrowsError(try StudioLookStore.validate(malformed))
        guard case .raw(let source)=try parent.workingSource()else{return XCTFail("DNG became JPEG")}
        let dir=try XCTUnwrap(Bundle.main.resourceURL?.appendingPathComponent("spektra"))
        let renderer=try NativeRenderer(directory:dir)
        let raw=try await renderer.decodeRaw(source,preview:true,pixelCeiling:350_000,settings:parent.recipe.rawSettings)
        let a=try await renderer.renderRaw(raw,recipe:base.recipe)
        let b=try await renderer.renderRaw(raw,recipe:shortProject.recipe)
        let c=try await renderer.renderRaw(raw,recipe:longProject.recipe)
        let center=try await renderer.renderRaw(raw,recipe:reset.recipe)
        XCTAssertEqual(a.pixels,center.pixels);XCTAssertNotEqual(a.pixels,b.pixels);XCTAssertNotEqual(b.pixels,c.pixels)
        var anotherDI=diProject.recipe;anotherDI.development?.printSeconds=540
        let diA=try await renderer.renderRaw(raw,recipe:diProject.recipe)
        let diB=try await renderer.renderRaw(raw,recipe:anotherDI)
        XCTAssertEqual(diA.pixels,diB.pixels)
        let originalRender=try await renderer.renderRaw(raw,recipe:parent.recipe)
        let dormantRender=try await renderer.renderRaw(raw,recipe:off.recipe)
        XCTAssertEqual(originalRender.pixels,dormantRender.pixels)
        XCTAssertEqual(try Data(contentsOf:fixture),original)
        XCTAssertEqual(sha(try Data(contentsOf:parent.source)),parent.hash)
    }

}
