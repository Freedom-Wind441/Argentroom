// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

@MainActor
struct NativeDevelopmentInspector:View {
    @ObservedObject var studio:StudioModel
    let accent:Color
    @State private var expanded=false
    private var value:NativeDevelopment{studio.recipe.resolvedDevelopment}
    private func clock(_ family:NativeDevelopmentFamily)->some View{
        let film=family == .film
        let active=studio.recipe.developmentAvailable(family)
        let seconds=value.seconds(family)
        return VStack(alignment:.leading,spacing:7){
            HStack{
                Text(film ? "Double-X · D-96":"银盐印片 2302 · D-97").font(.caption.weight(.medium))
                Spacer()
                Text(family.label(seconds)).font(.caption.monospacedDigit()).foregroundStyle(accent)
            }
            if active{
                Picker(film ? "底片冲洗时间":"印片冲洗时间",selection:Binding<Int>(get:{
                    family.stored(seconds) == 0 ? family.standard:seconds
                },set:{studio.updateDevelopment(family,seconds:$0)})){
                    ForEach(family.choices,id:\.self){time in
                        Text(family.label(time)+(time==family.standard ? " · 标准":"")).tag(time)
                    }
                }.pickerStyle(.menu)
                 .accessibilityIdentifier(film ? "native-film-development":"native-print-development")
            }else if seconds != 0{
                Text(film ? "当前底片不使用这一时钟，设置仅保留。":"当前相纸或扫描路线不使用这一时钟，设置仅保留。")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
    }
    var body:some View{
        NativeInspectorDisclosure(title:"冲洗工艺",icon:"timer",
            status:studio.recipe.developmentAvailable(.film)||studio.recipe.developmentAvailable(.printFilm) ? "离散拟合列":"休眠",
            identifier:"native-development-panel",accent:accent,expanded:$expanded){
            VStack(alignment:.leading,spacing:14){
                Text("Film Lab · 21 °C · 实验性光谱模型。每个时间对应已有独立感光曲线，不插值、不作为真实化学操作指导。")
                    .font(.caption).foregroundStyle(.secondary)
                if studio.recipe.developmentAvailable(.film)||value.filmSeconds != 0 {clock(.film)}
                if studio.recipe.developmentAvailable(.printFilm)||value.printSeconds != 0 {clock(.printFilm)}
            }
        }
    }
}
