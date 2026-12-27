import XCTest
import UIKit
final class StudioAdaptiveTests:XCTestCase {
    // Apple's simulator still executes legacy-resolution apps successfully;
    // assert the application's actual screenshot covers the modern screen.
    @MainActor private func assertModernViewport(_ app:XCUIApplication,file:StaticString=#filePath,line:UInt=#line){
        let view=app.screenshot().image.size
        let screen=XCUIScreen.main.screenshot().image.size
        XCTAssertGreaterThan(min(view.width,view.height)/min(screen.width,screen.height),0.91,
                             "App is letterboxed in the short dimension",file:file,line:line)
        XCTAssertGreaterThan(max(view.width,view.height)/max(screen.width,screen.height),0.91,
                             "App is letterboxed in the long dimension",file:file,line:line)
    }

    @MainActor func testIPhoneDockRetainsSelectedStock() throws{
        guard UIDevice.current.userInterfaceIdiom == .phone else {throw XCTSkip("Phone dock test")}
        let app=XCUIApplication()
        XCUIDevice.shared.orientation = .portrait
        app.launch()
        let sample=app.buttons["打开色彩测试图"]
        XCTAssertTrue(sample.waitForExistence(timeout:10));assertModernViewport(app);sample.tap()
        let search=app.textFields["film-search"].firstMatch
        XCTAssertTrue(search.waitForExistence(timeout:10));search.tap();search.typeText("Portra 400")
        let selected=app.buttons["film.kodak_portra_400"].firstMatch
        XCTAssertTrue(selected.waitForExistence(timeout:8))
        let hittable=NSPredicate(format:"hittable == true")
        expectation(for:hittable,evaluatedWith:selected)
        waitForExpectations(timeout:8)
        XCTAssertTrue(selected.isHittable,"Film search results must remain reachable with the keyboard open")
        selected.tap()
        XCTAssertTrue(selected.isSelected)
        app.buttons["mobile-panel-1"].tap()
        XCTAssertTrue(app.buttons["mobile-panel-1"].isSelected)
        app.buttons["mobile-panel-2"].tap()
        XCTAssertTrue(app.buttons["mobile-panel-2"].isSelected)
        app.buttons["mobile-panel-0"].tap()
        XCTAssertTrue(selected.waitForExistence(timeout:8));XCTAssertTrue(selected.isSelected)
        let screenshot=XCTAttachment(screenshot:XCUIScreen.main.screenshot());screenshot.name="iPhone-darkroom-native-dock";screenshot.lifetime = .keepAlways;add(screenshot)
    }
    @MainActor func testIPadPortraitLandscapeRetainsSelectedStock() throws{
        guard UIDevice.current.userInterfaceIdiom == .pad else {throw XCTSkip("iPad adaptive test")}
        let app=XCUIApplication()
        XCUIDevice.shared.orientation = .portrait
        app.launch()
        let sample=app.buttons["打开色彩测试图"]
        XCTAssertTrue(sample.waitForExistence(timeout:10));assertModernViewport(app);sample.tap()
        let search=app.textFields["film-search"].firstMatch
        XCTAssertTrue(search.waitForExistence(timeout:10));search.tap();search.typeText("Portra 400")
        let selected=app.buttons["film.kodak_portra_400"].firstMatch
        XCTAssertTrue(selected.waitForExistence(timeout:8))
        let hittable=NSPredicate(format:"hittable == true")
        expectation(for:hittable,evaluatedWith:selected)
        waitForExpectations(timeout:8)
        XCTAssertTrue(selected.isHittable,"Film search results must remain reachable with the keyboard open")
        selected.tap()
        XCTAssertTrue(selected.isSelected)
        XCUIDevice.shared.orientation = .landscapeLeft
        let moved=app.buttons["film.kodak_portra_400"].firstMatch
        XCTAssertTrue(moved.waitForExistence(timeout:8));XCTAssertTrue(moved.isSelected)
        assertModernViewport(app)
        let screenshot=XCTAttachment(screenshot:XCUIScreen.main.screenshot());screenshot.name="iPad-native-landscape-selected";screenshot.lifetime = .keepAlways;add(screenshot)
        XCUIDevice.shared.orientation = .portrait
        XCTAssertTrue(selected.waitForExistence(timeout:8));XCTAssertTrue(selected.isSelected)
        assertModernViewport(app)
        let portrait=XCTAttachment(screenshot:XCUIScreen.main.screenshot());portrait.name="iPad-native-portrait-selected";portrait.lifetime = .keepAlways;add(portrait)
    }
    @MainActor func testIPadSystemFilesRealRAW() throws{
        guard UIDevice.current.userInterfaceIdiom == .pad else{throw XCTSkip("iPad Files test")}
        let app=XCUIApplication()
        XCUIDevice.shared.orientation = .landscapeLeft
        app.launch()
        // CI puts the verified CC0 Sony original in this app's Documents
        // location before launch; choose it via the actual system importer.
        // Not in the production bundle, and no test-only import backdoor.
        let pickerButton=app.buttons["从文件导入 RAW 或照片"]
        XCTAssertTrue(pickerButton.waitForExistence(timeout:12));pickerButton.tap()
        let testName="Argentroom-Test-Sony-A7III"
        let testPredicate=NSPredicate(format:"label CONTAINS[c] %@",testName)
        // Actual prior hierarchy identified the document manager embedded
        // inside the app, with a local-storage sidebar and File View grid.
        // Restrict navigation to that visible sheet, never an unrelated
        // Argentroom navigation title or a non-running Files process.
        let local=app.cells["DOC.sidebar.item.On My iPad"]
        if local.waitForExistence(timeout:8),local.isHittable{local.tap()}
        let grid=app.collectionViews["File View"].firstMatch
        XCTAssertTrue(grid.waitForExistence(timeout:8))
        let folderPredicate=NSPredicate(format:"label BEGINSWITH[c] %@","Argentroom")
        let folder=grid.descendants(matching:.any).matching(folderPredicate).firstMatch
        if folder.waitForExistence(timeout:8) {
            if let reachable=grid.descendants(matching:.any).matching(folderPredicate).allElementsBoundByIndex.first(where:{$0.isHittable}){
                reachable.tap()
            }
        }
        var selected=app.descendants(matching:.any).matching(testPredicate).firstMatch
        if !selected.waitForExistence(timeout:8){
            let search=app.buttons["Search"].firstMatch
            if search.exists && search.isHittable{
                search.tap()
                let text=app.searchFields.firstMatch
                if text.waitForExistence(timeout:5){text.tap();text.typeText(testName)}
            }
            selected=app.descendants(matching:.any).matching(testPredicate).firstMatch
        }
        guard selected.waitForExistence(timeout:15),selected.isHittable else{
            let diagnostic=XCTAttachment(string:app.debugDescription);diagnostic.name="Actual-Files-picker-hierarchy";diagnostic.lifetime = .keepAlways;add(diagnostic)
            XCTFail("Real Files picker could not find the seeded verified Sony RAW")
            return
        }
        selected.tap()
        let receipt=app.staticTexts.containing(NSPredicate(format:"label CONTAINS %@","SHA-256 250784580ea5")).firstMatch
        XCTAssertTrue(receipt.waitForExistence(timeout:90),"Actual original RAW digest must be shown")
        XCUIDevice.shared.orientation = .portrait
        XCTAssertTrue(receipt.waitForExistence(timeout:12),"RAW document and receipt survive rotation")
        let portrait=XCTAttachment(screenshot:XCUIScreen.main.screenshot());portrait.name="iPad-real-RAW-from-system-Files";portrait.lifetime = .keepAlways;add(portrait)
        // This is a synthetic isolated simulator granted add-only permission
        // by CI where available. Never assume that permission on a real device.
        let monitor=addUIInterruptionMonitor(withDescription:"Photo album add-only authorization"){alert in
            for name in ["Allow","Allow Access","Add Photos","允许","好","OK"]{
                let button=alert.buttons[name]
                if button.exists {button.tap();return true}
            }
            return false
        }
        defer{removeUIInterruptionMonitor(monitor)}
        let export=app.buttons["导出照片"]
        XCTAssertTrue(export.waitForExistence(timeout:12));export.tap()
        let saved=app.staticTexts.containing(NSPredicate(format:"label CONTAINS %@ AND label CONTAINS %@","已保存","到相册")).firstMatch
        // A tap on the app lets XCTest invoke a real system interruption monitor.
        if !saved.waitForExistence(timeout:5) && app.exists {app.tap()}
        XCTAssertTrue(saved.waitForExistence(timeout:180),"Actual full RAW decode/render and PhotoKit save must complete")
        let receiptAfter=XCTAttachment(screenshot:XCUIScreen.main.screenshot());receiptAfter.name="iPad-real-RAW-export-confirmed";receiptAfter.lifetime = .keepAlways;add(receiptAfter)
    }
}
