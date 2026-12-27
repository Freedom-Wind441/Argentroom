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
