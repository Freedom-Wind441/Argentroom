// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

/// Editable raw scan-stage points, with the effective master overlaid when
/// contrast is active. Channel browsing is presentation-only.
@MainActor
struct NativeCurveInspector:View {
    @ObservedObject var studio:StudioModel
    let accent:Color
    @State private var expanded=false
    @State private var channel:NativeCurveChannel = .master
    @State private var selected=0
    private var curve:NativeToneCurve{studio.recipe.resolvedToneCurve}
    private var raw:[NativeCurvePoint]{curve.points(channel)}
    private var points:[NativeCurvePoint]{raw.isEmpty ? NativeToneCurve.identity:raw}
    private var index:Int{max(0,min(selected,points.count-1))}
    private var channelInk:Color{
        switch channel{case .master:return accent;case .red:return .red;case .green:return .green;case .blue:return .blue}
    }
    private var coordinateBounds:ClosedRange<Double>{
        let lower=index==0 ? 0:points[index-1].x+0.00002
        let upper=index==points.count-1 ? 1:points[index+1].x-0.00002
        // Imported extremely close valid points remain preserved. The
        // current position is always in the edit interval.
        return min(lower,points[index].x)...max(upper,points[index].x)
    }
    private func editPoint(x:Double?=nil,y:Double?=nil){
        var p=points
        if let x{p[index].x=x}
        if let y{p[index].y=y}
        studio.updateToneCurve{$0.set(p,for:channel)}
    }
    private func addPoint(){
        var p=points
        guard p.count<16 else{return}
        if p.count==1 {
            let value=p[0].x<0.5 ? 1.0:0.0
            let at=p[0].x<0.5 ? 1:0
            p.insert(NativeCurvePoint(x:value,y:value),at:at)
            studio.updateToneCurve{$0.set(p,for:channel)};selected=at
            return
        }
        guard let gap=(0..<(p.count-1)).max(by:{p[$0+1].x-p[$0].x<p[$1+1].x-p[$1].x}),
              p[gap+1].x-p[gap].x>=0.00006 else{return}
        let x=(p[gap].x+p[gap+1].x)/2
        let graph=curve.samples(channel,count:256)
        let v=x*255;let lo=Int(v);let hi=min(255,lo+1)
        let y=graph.count==256 ? Double(graph[lo])+(Double(graph[hi])-Double(graph[lo]))*(v-Double(lo)) : x
        p.insert(NativeCurvePoint(x:x,y:y),at:gap+1)
        studio.updateToneCurve{$0.set(p,for:channel)}
        selected=gap+1
    }
    private func removePoint(){
        guard !raw.isEmpty,points.count>2,index>0,index<points.count-1 else{return}
        var p=points;p.remove(at:index);studio.updateToneCurve{$0.set(p,for:channel)}
        selected=max(0,index-1)
    }
    private func coordinate(_ title:String,value:Binding<Double>,range:ClosedRange<Double>)->some View{
        VStack(spacing:4){
            HStack{
                Text(title).font(.caption)
                Spacer()
                Text(value.wrappedValue.formatted(.number.precision(.fractionLength(3)))).font(.caption.monospacedDigit()).foregroundStyle(accent)
            }
            if range.lowerBound<range.upperBound {
                Slider(value:value,in:range,onEditingChanged:{editing in
                    if editing{studio.beginAdjustment()}else{studio.endAdjustment()}
                }).accessibilityLabel(title)
            }
        }
    }
    var body:some View{
        DisclosureGroup(isExpanded:$expanded){
            VStack(alignment:.leading,spacing:12){
                Text("真实扫描曲线 · 对比度先于主曲线，再按 RGB 通道处理。虚线为组合后的有效主曲线。不改变底片、相纸或原片。")
                    .font(.caption).foregroundStyle(.secondary)
                Toggle("启用扫描曲线",isOn:Binding(get:{curve.active},set:{v in
                    studio.updateToneCurve{$0.active=v}
                })).accessibilityIdentifier("native-curve-enabled")
                VStack(spacing:4){
                    HStack{
                        Text("对比度").font(.subheadline);Spacer()
                        Text(String(format:"%+.0f",curve.contrast)).font(.caption.monospacedDigit()).foregroundStyle(accent)
                    }
                    Slider(value:Binding(get:{curve.contrast},set:{v in
                        studio.updateToneCurve{$0.contrast=v;if v != 0{$0.active=true}}
                    }),in:-100...100,onEditingChanged:{editing in
                        if editing{studio.beginAdjustment()}else{studio.endAdjustment()}
                    }).accessibilityIdentifier("native-curve-contrast")
                }
                Picker("曲线通道",selection:$channel){
                    ForEach(NativeCurveChannel.allCases){ch in Text(ch.title).tag(ch)}
                }.pickerStyle(.menu).accessibilityIdentifier("native-curve-channel")
                plot
                ScrollView(.horizontal,showsIndicators:false){
                    HStack(spacing:6){
                        ForEach(points.indices,id:\.self){i in
                            Button{selected=i}label:{
                                Text("\(i+1)").font(.caption.monospacedDigit().weight(.medium))
                                    .frame(minWidth:44,minHeight:44)
                                    .background(i==index ? channelInk.opacity(0.22):.white.opacity(0.05),in:RoundedRectangle(cornerRadius:8))
                            }.buttonStyle(.plain).accessibilityLabel("曲线控制点 \(i+1)")
                             .accessibilityAddTraits(i==index ? .isSelected:[])
                        }
                    }
                }.accessibilityIdentifier("native-curve-points")
                coordinate("输入",value:Binding(get:{points[index].x},set:{editPoint(x:$0)}),range:coordinateBounds)
                coordinate("输出",value:Binding(get:{points[index].y},set:{editPoint(y:$0)}),range:0...1)
                HStack(spacing:8){
                    Button("添加点",action:addPoint).disabled(points.count>=16)
                    Spacer()
                    Button("移除点",action:removePoint).disabled(raw.isEmpty||points.count<=2||index==0||index==points.count-1)
                }.buttonStyle(.bordered).font(.caption)
                Button("重置当前通道"){
                    studio.updateToneCurve{$0.set([],for:channel)};selected=0
                }.font(.caption).buttonStyle(.bordered)
                 .accessibilityIdentifier("native-curve-reset-channel")
                if !curve.active && curve.hasSettings {
                    Text("当前曲线休眠。所有数值与节点仍保存在配方中。")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }.padding(.top,8)
        }label:{
            HStack{
                Label("反差与曲线",systemImage:"chart.xyaxis.line").font(.subheadline.weight(.semibold))
                Spacer()
                Text(curve.active ? "启用":curve.hasSettings ? "休眠":"中性").font(.caption).foregroundStyle(accent)
            }
        }.padding(10).background(Color.white.opacity(0.035),in:RoundedRectangle(cornerRadius:12))
         .accessibilityIdentifier("native-tone-curve")
    }
    private var plot:some View{
        let sample=curve.samples(channel)
        let effective=channel == .master && curve.active && curve.contrast != 0 ? curve.samples(.master,composed:true):[]
        let controls=points
        let ink=channelInk
        return Canvas{context,size in
            let inset:CGFloat=12
            let w=max(1,size.width-inset*2),h=max(1,size.height-inset*2)
            func point(_ x:Double,_ y:Double)->CGPoint{CGPoint(x:inset+w*CGFloat(x),y:inset+h*(1-CGFloat(y)))}
            var grid=Path()
            for n in 0...4{
                let x=Double(n)/4
                grid.move(to:point(x,0));grid.addLine(to:point(x,1))
                grid.move(to:point(0,x));grid.addLine(to:point(1,x))
            }
            context.stroke(grid,with:.color(.white.opacity(0.12)),lineWidth:0.6)
            var diagonal=Path();diagonal.move(to:point(0,0));diagonal.addLine(to:point(1,1))
            context.stroke(diagonal,with:.color(.white.opacity(0.25)),style:StrokeStyle(lineWidth:1,dash:[4,4]))
            func line(_ values:[Float],effective:Bool){
                guard values.count>1 else{return}
                var path=Path()
                for (i,v) in values.enumerated(){
                    let p=point(Double(i)/Double(values.count-1),Double(v))
                    if i==0{path.move(to:p)}else{path.addLine(to:p)}
                }
                context.stroke(path,with:.color(ink.opacity(effective ? 0.5:1)),style:StrokeStyle(lineWidth:effective ? 1:2,dash:effective ? [4,3]:[]))
            }
            line(effective,effective:true);line(sample,effective:false)
            for (i,p) in controls.enumerated(){
                let center=point(p.x,p.y);let radius:CGFloat=i==index ? 5:3.2
                let box=CGRect(x:center.x-radius,y:center.y-radius,width:radius*2,height:radius*2)
                context.fill(Path(ellipseIn:box),with:.color(ink))
                if i==index{context.stroke(Path(ellipseIn:box.insetBy(dx:-2,dy:-2)),with:.color(.white.opacity(0.75)),lineWidth:1)}
            }
        }.frame(height:148).background(.black.opacity(0.34),in:RoundedRectangle(cornerRadius:10))
         .accessibilityHidden(true)
    }
}
