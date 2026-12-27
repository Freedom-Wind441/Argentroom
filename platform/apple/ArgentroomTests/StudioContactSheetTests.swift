// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
@testable import Argentroom

final class StudioContactSheetTests:XCTestCase{
    @MainActor func testActualProofsKeepActiveRecipeUntilExplicitApply()async throws{
        let studio=StudioModel();studio.openSample()
        let request=StudioContactRequest(source:studio.photoIdentity,recipe:studio.recipe,
            stocks:["fujifilm_velvia_100","kodak_portra_400","kodak_tri_x_400"])
        var entries:[StudioContactProof]=[]
        await studio.buildContactProofs(request){entries.append($0)}
        XCTAssertEqual(entries.count,3);XCTAssertEqual(studio.recipe,request.recipe);XCTAssertEqual(studio.photoIdentity,request.source)
        XCTAssertTrue(entries.allSatisfy{$0.failure==nil&&$0.image != nil&&$0.width*$0.height<=650_000})
        let bytes=entries.compactMap{$0.image?.pngData()};XCTAssertEqual(bytes.count,3);XCTAssertEqual(Set(bytes).count,3)
        XCTAssertEqual(studio.contactSourceLabel,"测试图 · 非实拍")
        XCTAssertTrue(studio.applyContactStock("kodak_portra_400",request:request));XCTAssertEqual(studio.recipe.film,"kodak_portra_400")
        XCTAssertFalse(studio.applyContactStock("kodak_tri_x_400",request:request),"Stale request cannot change a newer recipe")
        studio.undo();XCTAssertEqual(studio.recipe,request.recipe)
    }
    @MainActor func testRealOriginalRAWProofsShareCropAndPreserveFullRecipe()async throws{
        let fixture=try XCTUnwrap(Bundle(for:Self.self).url(forResource:"iphone_xs",withExtension:"dng",subdirectory:"Fixtures"))
        let before=try Data(contentsOf:fixture),studio=StudioModel()
        studio.openFile(fixture)
        for _ in 0..<200 where !studio.isRaw || !studio.hasPhoto{try await Task.sleep(nanoseconds:100_000_000)}
        XCTAssertTrue(studio.isRaw&&studio.hasPhoto);XCTAssertTrue(studio.sourceReceipt.contains("50bc64ee8cfb"))
        studio.recipe.rawImport=RawImportSettings(mode:.daylight)
        studio.recipe.crop=NativeCrop(centerX:0.52,centerY:0.48,sizeX:0.6,sizeY:0.45)
        studio.recipe.frame=FilmFrame(format:.full35,fog:0.3,leaks:0.4)
        studio.recipe.filmEV=0.4
        let original=studio.recipe
        let req=StudioContactRequest(source:studio.photoIdentity,recipe:original,stocks:["fujifilm_velvia_100","kodak_portra_400"])
        var proof:[StudioContactProof]=[];await studio.buildContactProofs(req){proof.append($0)}
        XCTAssertEqual(proof.count,2);XCTAssertTrue(proof.allSatisfy{$0.failure==nil&&$0.image != nil&&$0.width*$0.height<=650_000})
        XCTAssertEqual(proof.first?.width,proof.last?.width);XCTAssertEqual(proof.first?.height,proof.last?.height)
        XCTAssertNotEqual(proof.first?.image?.pngData(),proof.last?.image?.pngData())
        XCTAssertEqual(studio.recipe,original);XCTAssertEqual(try Data(contentsOf:fixture),before)
        XCTAssertTrue(studio.applyContactStock("kodak_portra_400",request:req))
        XCTAssertEqual(studio.recipe.crop,original.crop);XCTAssertEqual(studio.recipe.rawImport,original.rawImport)
        XCTAssertEqual(studio.recipe.frame,original.frame);XCTAssertEqual(studio.recipe.filmEV,original.filmEV)
    }
    @MainActor func testSwitchStockSelectsRealDefaultPaperWhileReselectPreservesChoice()throws{
        let studio=StudioModel()
        let portra=try XCTUnwrap(studio.films.first{$0.id=="kodak_portra_400"})
        let vision=try XCTUnwrap(studio.films.first{$0.id=="kodak_vision3_500t"})
        let slide=try XCTUnwrap(studio.films.first{$0.id=="fujifilm_velvia_100"})
        studio.recipe.film=portra.id;studio.recipe.paperID="kodak_2383"
        studio.recipe.printHighlightExpansion=true
        XCTAssertTrue(studio.canExpandPrintHighlights)
        studio.selectFilm(portra);XCTAssertEqual(studio.recipe.paperID,"kodak_2383")
        studio.selectFilm(vision);XCTAssertEqual(studio.recipe.film,vision.id);XCTAssertEqual(studio.recipe.paperID,"")
        studio.recipe.paperID="kodak_portra_endura"
        studio.selectFilm(slide);XCTAssertTrue(studio.recipe.paperID.isEmpty)
        XCTAssertFalse(studio.canExpandPrintHighlights)
        XCTAssertTrue(studio.recipe.highlightExpansionEnabled,"Dormant flag is preserved, not active on a slide")
        studio.selectFilm(portra);XCTAssertTrue(studio.recipe.paperID.isEmpty)
        XCTAssertTrue(studio.canExpandPrintHighlights)
        studio.recipe.paperID="ilford_multigrade_iv_rc"
        XCTAssertFalse(studio.canExpandPrintHighlights)
    }
    @MainActor func testCancelledContactSequenceDoesNotCompleteOtherProofsOrApplyAnything()async throws{
        let studio=StudioModel();studio.openSample()
        let request=StudioContactRequest(source:studio.photoIdentity,recipe:studio.recipe,stocks:studio.contactSheetDefaults)
        var completed=0
        let task=Task{@MainActor in
            await studio.buildContactProofs(request){_ in
                completed += 1
                withUnsafeCurrentTask{$0?.cancel()}
            }
        }
        await task.value
        XCTAssertEqual(completed,1);XCTAssertEqual(studio.recipe,request.recipe)
        var stale=0;studio.recipe.filmEV=0.2
        await studio.buildContactProofs(request){_ in stale+=1}
        XCTAssertEqual(stale,0);XCTAssertFalse(studio.applyContactStock("kodak_portra_400",request:request))
    }
    @MainActor func testNativeOutputRouteSurvivesStockSelectionAndProof()async throws{
        let studio=StudioModel();studio.openSample()
        let portra=try XCTUnwrap(studio.films.first{$0.id=="kodak_portra_400"})
        let vision=try XCTUnwrap(studio.films.first{$0.id=="kodak_vision3_500t"})
        let slide=try XCTUnwrap(studio.films.first{$0.id=="fujifilm_velvia_100"})
        studio.selectFilm(portra);studio.recipe.outputRoute = .digitalIntermediate
        studio.recipe.digitalBlueCompensation=true
        studio.recipe.printHighlightExpansion=true
        XCTAssertFalse(studio.canExpandPrintHighlights)
        let req=StudioContactRequest(source:studio.photoIdentity,recipe:studio.recipe,stocks:[portra.id,vision.id,slide.id])
        var entries:[StudioContactProof]=[]
        await studio.buildContactProofs(req){entries.append($0)}
        XCTAssertEqual(entries.count,3);XCTAssertTrue(entries.allSatisfy{$0.failure==nil&&$0.image != nil})
        XCTAssertTrue(entries[0].paper.contains("DI"));XCTAssertTrue(entries[1].paper.contains("DI"))
        XCTAssertEqual(entries[2].paper,"直接扫描")
        XCTAssertTrue(studio.applyContactStock(vision.id,request:req))
        XCTAssertEqual(studio.recipe.resolvedRoute,.digitalIntermediate)
        XCTAssertTrue(studio.recipe.digitalBlueCompensation ?? false)
        studio.selectFilm(slide);XCTAssertEqual(studio.recipe.resolvedRoute,.directScan)
        studio.selectFilm(portra);XCTAssertEqual(studio.recipe.resolvedRoute,.paperPrint)
        XCTAssertTrue(studio.canExpandPrintHighlights)
        XCTAssertTrue(studio.recipe.highlightExpansionEnabled)
    }

}
