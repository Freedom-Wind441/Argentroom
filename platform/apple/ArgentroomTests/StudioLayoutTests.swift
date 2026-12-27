// SPDX-License-Identifier: GPL-3.0-or-later
import XCTest
@testable import Argentroom

final class StudioLayoutTests:XCTestCase {
    func testWorkspaceVisibilityAndLargeTextFollowActualAvailableWidth(){
        for w in [320.0,600,770,771,800,1100,1101,1376] {
            for h in [300.0,440,441,900] {
                for pad in [true,false]{
                    let m=StudioLayout.resolve(width:w,height:h,isPad:pad,accessibility:false)
                    XCTAssertEqual(m.wide,w>770 && (h>440 || pad))
                    XCTAssertEqual(m.threeColumn,m.wide && w>1100)
                    XCTAssertEqual(StudioLayout.resolve(width:w,height:h,isPad:pad,accessibility:true),
                                   StudioLayout(wide:false,threeColumn:false))
                }
            }
        }
    }
    func testTemporaryClippingAndDragShareSameVisibleOrigin(){
        let clipped=StudioPanelWidth(saved:390,lower:260,upper:368)
        XCTAssertEqual(clipped.width(0),368)
        XCTAssertEqual(clipped.width(-1),367)
        XCTAssertEqual(clipped.width(-35),333)
        XCTAssertEqual(clipped.width(100),368)
        XCTAssertEqual(clipped.width(-1000),260)
        let expanded=StudioPanelWidth(saved:390,lower:260,upper:390)
        XCTAssertEqual(expanded.width(0),390)
        for width in 771...1500 {
            let tri=width>1100
            let upper=min(390,Double(width)*(tri ? 0.36:0.46))
            for saved in [220.0,312,390,450]{
                let panel=StudioPanelWidth(saved:saved,lower:260,upper:upper)
                for d in [-400.0,-12,0,12,400]{
                    XCTAssertTrue((260...upper).contains(panel.width(d)))
                    XCTAssertEqual(panel.width(0),min(upper,max(260,saved)))
                }
            }
        }
    }
}
