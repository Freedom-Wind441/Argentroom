import XCTest
final class StudioAdaptiveTests:XCTestCase {
    @MainActor func testIPadPortraitLandscapeRetainsSelectedStock() throws{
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
