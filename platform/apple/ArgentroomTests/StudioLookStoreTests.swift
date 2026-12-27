import XCTest
@testable import Argentroom

final class StudioLookStoreTests:XCTestCase{
    @MainActor func testTwoWindowsSaveWithoutOverwritingAndApplicationIsOneUndo() throws{
        let folder=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? FileManager.default.removeItem(at:folder)}
        let store=StudioLookStore(directory:folder)
        let a=StudioModel(lookStore:store),b=StudioModel(lookStore:store)
        a.recipe.film="kodak_portra_400";a.recipe.filmEV=0.65;a.recipe.shadows=44
        a.recipe.displayGrade=NativeDisplayGrade(saturation:28,vibrance:15,gamut:33)
        a.recipe.creativeWhiteBalance=NativeCreativeWB(temperature:35,tint:-20)
        XCTAssertTrue(a.saveLook("傍晚"))
        b.recipe.filmEV = -0.5
        XCTAssertTrue(b.saveLook("清晨"))
        let loaded=try store.load()
        XCTAssertEqual(loaded.count,2)
        XCTAssertEqual(Set(loaded.map(\.name)),Set(["傍晚","清晨"]))
        let saved=try XCTUnwrap(loaded.first(where:{$0.name=="傍晚"}))
        XCTAssertEqual(saved.recipe,a.recipe)
        b.refreshLooks()
        let before=b.recipe
        XCTAssertTrue(b.applyLook(saved.id))
        XCTAssertEqual(b.recipe,a.recipe)
        XCTAssertEqual(b.recipe.displayGrade,a.recipe.displayGrade)
        XCTAssertEqual(b.recipe.creativeWhiteBalance,a.recipe.creativeWhiteBalance)
        b.undo();XCTAssertEqual(b.recipe,before)
        XCTAssertFalse(b.saveLook("清晨"))
        XCTAssertEqual(try store.load().count,2)
    }
    @MainActor func testInvalidColorRecipeAndCorruptStoreCannotReplaceOriginal() throws{
        let folder=FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString,isDirectory:true)
        defer{try? FileManager.default.removeItem(at:folder)}
        let store=StudioLookStore(directory:folder)
        let model=StudioModel(lookStore:store)
        model.recipe.filmEV = .nan
        XCTAssertFalse(model.saveLook("cannot save invalid numeric values"))
        XCTAssertTrue(try store.load().isEmpty)
        model.recipe.filmEV=0
        model.recipe.creativeWhiteBalance=NativeCreativeWB(temperature:101,tint:-20)
        XCTAssertFalse(model.saveLook("invalid creative temperature"))
        XCTAssertTrue(try store.load().isEmpty)
        model.recipe.creativeWhiteBalance=nil
        XCTAssertTrue(model.saveLook("Valid"))
        let file=try XCTUnwrap(store.file)
        let corrupted=Data("{broken:".utf8)
        try corrupted.write(to:file,options:.atomic)
        // Even a previously loaded window cannot replace an unreadable store.
        XCTAssertFalse(model.saveLook("new"))
        XCTAssertEqual(try Data(contentsOf:file),corrupted)
        let later=StudioModel(lookStore:store)
        XCTAssertFalse(later.lookStoreWritable)
        XCTAssertFalse(later.saveLook("new"))
        XCTAssertEqual(try Data(contentsOf:file),corrupted)
    }
}
