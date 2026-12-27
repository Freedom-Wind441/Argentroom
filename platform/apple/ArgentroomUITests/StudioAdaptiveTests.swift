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
        XCTAssertTrue(selected.waitForExistence(timeout:8));selected.tap()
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
        XCTAssertTrue(selected.waitForExistence(timeout:8));selected.tap()
        XCTAssertTrue(selected.isSelected)
        XCUIDevice.shared.orientation = .landscapeLeft
        let moved=app.buttons["film.kodak_portra_400"].firstMatch
        XCTAssertTrue(moved.waitForExistence(timeout:8));XCTAssertTrue(moved.isSelected)
        let screenshot=XCTAttachment(screenshot:app.screenshot());screenshot.name="iPad-native-landscape-selected";screenshot.lifetime = .keepAlways;add(screenshot)
        XCUIDevice.shared.orientation = .portrait
        XCTAssertTrue(selected.waitForExistence(timeout:8));XCTAssertTrue(selected.isSelected)
        let portrait=XCTAttachment(screenshot:app.screenshot());portrait.name="iPad-native-portrait-selected";portrait.lifetime = .keepAlways;add(portrait)
    }
}
