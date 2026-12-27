import XCTest
import UIKit
final class StudioAdaptiveTests:XCTestCase {
    @MainActor func testIPhoneDockRetainsSelectedStock() throws{
        guard UIDevice.current.userInterfaceIdiom == .phone else {throw XCTSkip("Phone dock test")}
        let app=XCUIApplication()
        XCUIDevice.shared.orientation = .portrait
        app.launch()
        let sample=app.buttons["打开色彩测试图"]
        XCTAssertTrue(sample.waitForExistence(timeout:10));sample.tap()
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
        let screenshot=XCTAttachment(screenshot:app.screenshot());screenshot.name="iPhone-darkroom-native-dock";screenshot.lifetime = .keepAlways;add(screenshot)
    }
    @MainActor func testIPadPortraitLandscapeRetainsSelectedStock() throws{
        guard UIDevice.current.userInterfaceIdiom == .pad else {throw XCTSkip("iPad adaptive test")}
        let app=XCUIApplication()
        XCUIDevice.shared.orientation = .portrait
        app.launch()
        let sample=app.buttons["打开色彩测试图"]
        XCTAssertTrue(sample.waitForExistence(timeout:10));sample.tap()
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
        let screenshot=XCTAttachment(screenshot:app.screenshot());screenshot.name="iPad-native-landscape-selected";screenshot.lifetime = .keepAlways;add(screenshot)
        XCUIDevice.shared.orientation = .portrait
        XCTAssertTrue(selected.waitForExistence(timeout:8));XCTAssertTrue(selected.isSelected)
        let portrait=XCTAttachment(screenshot:app.screenshot());portrait.name="iPad-native-portrait-selected";portrait.lifetime = .keepAlways;add(portrait)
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
        let files=XCUIApplication(bundleIdentifier:"com.apple.DocumentsApp")
        let testPredicate=NSPredicate(format:"label CONTAINS[c] %@",testName)
        func target(_ root:XCUIApplication)->XCUIElement{
            root.descendants(matching:.any).matching(testPredicate).firstMatch
        }
        var selected=target(app)
        if !selected.waitForExistence(timeout:3){
            // The system document manager can be hosted in the app or in the
            // Files process depending on simulator runtime. Use its visible UI.
            let roots=[app,files]
            for root in roots {
                let search=root.searchFields.firstMatch
                if search.exists && search.isHittable{search.tap();search.typeText(testName);break}
                let browse=root.buttons["Browse"].firstMatch
                if browse.exists && browse.isHittable{browse.tap()}
                let local=root.descendants(matching:.any).matching(NSPredicate(format:"label == %@","On My iPad")).firstMatch
                if local.exists && local.isHittable{local.tap()}
                let folder=root.descendants(matching:.any).matching(NSPredicate(format:"label == %@","Argentroom")).firstMatch
                if folder.exists && folder.isHittable{folder.tap()}
            }
        }
        selected=target(app)
        if !selected.waitForExistence(timeout:5){selected=target(files)}
        XCTAssertTrue(selected.waitForExistence(timeout:8),"Real Files picker could not find the seeded verified Sony RAW")
        selected.tap()
        let receipt=app.staticTexts.containing(NSPredicate(format:"label CONTAINS %@","SHA-256 250784580ea5")).firstMatch
        XCTAssertTrue(receipt.waitForExistence(timeout:90),"Actual original RAW digest must be shown")
        XCUIDevice.shared.orientation = .portrait
        XCTAssertTrue(receipt.waitForExistence(timeout:12),"RAW document and receipt survive rotation")
        let portrait=XCTAttachment(screenshot:app.screenshot());portrait.name="iPad-real-RAW-from-system-Files";portrait.lifetime = .keepAlways;add(portrait)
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
        let receiptAfter=XCTAttachment(screenshot:app.screenshot());receiptAfter.name="iPad-real-RAW-export-confirmed";receiptAfter.lifetime = .keepAlways;add(receiptAfter)
    }
}
