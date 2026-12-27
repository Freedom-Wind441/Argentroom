import XCTest
@testable import Argentroom

final class RecipeHistoryTests:XCTestCase {
    @MainActor func testOneSliderGestureIsOneUndo(){
        let model=StudioModel()
        let initial=model.recipe
        model.beginAdjustment()
        model.recipe.shadows=20;model.recipe.shadows=40;model.recipe.shadows=80
        model.endAdjustment()
        XCTAssertTrue(model.canUndo)
        model.undo();XCTAssertEqual(model.recipe,initial);XCTAssertFalse(model.canUndo)
        model.redo();XCTAssertEqual(model.recipe.shadows,80);XCTAssertTrue(model.canUndo)
        model.undo();model.recipe.highlights = -30
        XCTAssertFalse(model.canRedo)
    }
    @MainActor func testMaterialPairingAndAdjustmentReset(){
        let model=StudioModel()
        guard let color=model.films.first(where:{$0.id=="kodak_portra_400"}),
              let silver=model.films.first(where:{$0.id=="kodak_tri_x_400"}),
              let slide=model.films.first(where:{$0.id=="fujifilm_velvia_100"}) else{return XCTFail("Missing real catalog")}
        XCTAssertEqual(model.papers.count,13)
        model.selectFilm(color);XCTAssertEqual(model.compatiblePapers.count,13)
        model.recipe.paperID="kodak_portra_endura"
        model.selectFilm(silver);XCTAssertEqual(model.recipe.paperID,"")
        XCTAssertTrue(model.compatiblePapers.allSatisfy{$0.monochrome})
        model.recipe.paperID="ilford_multigrade_iv_rc";model.recipe.filmEV=1;model.recipe.shadows=80
        model.resetAdjustments()
        XCTAssertEqual(model.recipe.film,silver.id);XCTAssertEqual(model.recipe.paperID,"ilford_multigrade_iv_rc")
        XCTAssertEqual(model.recipe.shadows,0);XCTAssertEqual(model.recipe.filmEV,0)
        model.selectFilm(slide);XCTAssertTrue(model.compatiblePapers.isEmpty);XCTAssertEqual(model.recipe.paperID,"")
    }
}
