// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

struct StudioLayout:Equatable {
    let wide:Bool
    let threeColumn:Bool
    static func resolve(width:Double,height:Double,isPad:Bool,accessibility:Bool)->StudioLayout {
        let wide=width>770 && (height>440 || isPad) && !accessibility
        return StudioLayout(wide:wide,threeColumn:wide && width>1100)
    }
}

struct StudioPanelWidth {
    let saved:Double
    let lower:Double
    let upper:Double
    // Layout, gesture origin and spoken accessibility value share this exact
    // clamped preferred width. Temporary window shrink does not overwrite it.
    func width(_ offset:Double)->Double{
        let visible=min(upper,max(lower,saved))
        return min(upper,max(lower,visible+offset))
    }
}


/// Dimensions are measured in the active window, not the device/model or screen orientation.
/// Large text always keeps a single reachable card column. Wide workspaces reuse existing
/// developed proof pixels in a large native viewport, instead of generating larger images.
struct StudioContactLayout:Equatable {
    let focused:Bool
    let split:Bool
    let columns:Int
    let proofHeight:Double
    static func resolve(width:Double,height:Double,accessibility:Bool)->StudioContactLayout{
        let content=max(1,min(1220,width-36))
        let focused=width>=760 && height>=420 && !accessibility
        let split=focused && width>=1120 && width>height*1.12
        let columns=accessibility ? 1 : (split ? 2 : (focused && content>=750 ? 3 : (content>=308 ? 2:1)))
        let proofHeight=focused ? min(440,max(225,height*(split ? 0.49:0.32))) : 0
        return StudioContactLayout(focused:focused,split:split,columns:columns,proofHeight:proofHeight)
    }
}
