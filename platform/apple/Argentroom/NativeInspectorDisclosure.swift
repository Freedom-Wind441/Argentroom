// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

/// An explicit header button is its own accessibility element. Applying an
/// identifier to a SwiftUI DisclosureGroup container contaminated every
/// slider and button inside it on iOS 26; this avoids that actual AX bug.
struct NativeInspectorDisclosure<Content:View>:View{
    let title:String,icon:String,status:String,identifier:String
    let accent:Color
    @Binding var expanded:Bool
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    let content:Content
    init(title:String,icon:String,status:String,identifier:String,accent:Color,expanded:Binding<Bool>,
         @ViewBuilder content:()->Content){
        self.title=title;self.icon=icon;self.status=status;self.identifier=identifier
        self.accent=accent;_expanded=expanded;self.content=content()
    }
    var body:some View{
        VStack(alignment:.leading,spacing:8){
            Button{
                withAnimation(reduceMotion ? nil:.easeInOut(duration:0.18)){expanded.toggle()}
            }label:{
                HStack(spacing:9){
                    Label(title,systemImage:icon).font(.subheadline.weight(.semibold)).fixedSize(horizontal:false,vertical:true)
                    Spacer(minLength:4)
                    Text(status).font(.caption.monospacedDigit()).foregroundStyle(accent)
                    Image(systemName:expanded ? "chevron.up":"chevron.down").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                }.frame(maxWidth:.infinity,minHeight:44,alignment:.leading).contentShape(Rectangle())
            }.buttonStyle(.plain)
             .accessibilityLabel(title).accessibilityValue(status+(expanded ? "，已展开":"，已折叠"))
             .accessibilityHint(expanded ? "收起控件":"展开控件").accessibilityIdentifier(identifier)
             // The true 44pt header, not the transient position of its
             // icon/text descendants, is the accessible activation target.
             .accessibilityActivationPoint(UnitPoint.center)
            if expanded{content}
        }.padding(10).background(Color.white.opacity(0.035),in:RoundedRectangle(cornerRadius:12))
    }
}
