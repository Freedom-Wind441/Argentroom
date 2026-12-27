import XCTest
import UIKit
@testable import Argentroom

final class PhotoWipeTests:XCTestCase{
    @MainActor func testSplitGeometryRemainsInImageCoordinatesWhenZoomed(){
        let bounds=CGRect(x:0,y:0,width:480,height:320)
        let first=PhotoViewport.wipeGeometry(bounds:bounds,fraction:0.25,zoom:1)
        let zoomed=PhotoViewport.wipeGeometry(bounds:bounds,fraction:0.25,zoom:4)
        XCTAssertEqual(first.0,CGRect(x:0,y:0,width:120,height:320))
        XCTAssertEqual(first.0,zoomed.0)
        XCTAssertEqual(first.1.midX,zoomed.1.midX,accuracy:0.001)
        XCTAssertEqual(zoomed.1.width*4,first.1.width,accuracy:0.001)
        XCTAssertEqual(PhotoViewport.wipeGeometry(bounds:bounds,fraction:-1,zoom:1).0.width,0)
        XCTAssertEqual(PhotoViewport.wipeGeometry(bounds:bounds,fraction:2,zoom:1).0.width,480)
        XCTAssertEqual(PhotoViewport.wipeGeometry(bounds:bounds,fraction:.nan,zoom:1).0.width,240)
    }
}
