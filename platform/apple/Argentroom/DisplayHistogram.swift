// Actual SDR display statistics. No RAW sensor clipping inference.
// GPL-3.0-or-later.
import Foundation
import SwiftUI

struct DisplayHistogram:Sendable,Equatable {
    let red:[UInt32]
    let green:[UInt32]
    let blue:[UInt32]
    let luma:[UInt32]
    let samples:UInt32
    let nearBlack:UInt32
    let nearWhite:UInt32
    let anyHighChannel:UInt32
    func percent(_ count:UInt32)->Double{samples==0 ? 0:Double(count)*100/Double(samples)}
}
extension Raster {
    func displayHistogram(maxSamples:UInt32=2_000_000)->DisplayHistogram?{
        var native=ARDisplayHistogram()
        let status=pixels.withUnsafeBytes{bytes -> Int32 in
            guard let p=bytes.bindMemory(to:UInt8.self).baseAddress else{return -1}
            return ar_display_histogram(p,bytes.count,Int32(width),Int32(height),maxSamples,&native)
        }
        guard status==0,native.samples>0 else{return nil}
        func bins<T>(_ value:inout T)->[UInt32]{
            withUnsafeBytes(of:&value){Array($0.bindMemory(to:UInt32.self))}
        }
        return DisplayHistogram(red:bins(&native.red),green:bins(&native.green),blue:bins(&native.blue),
            luma:bins(&native.luma),samples:native.samples,nearBlack:native.near_black,nearWhite:native.near_white,
            anyHighChannel:native.any_high_channel)
    }
}
struct DisplayHistogramPanel:View {
    let histogram:DisplayHistogram
    let includesFrame:Bool
    var body:some View {
        VStack(alignment:.leading,spacing:8){
            HStack{
                Text("成片直方图").font(.headline)
                Spacer()
                Text("RGB / LUMA").font(.caption2.monospaced()).foregroundStyle(.secondary)
            }
            let peak=max(1,max(histogram.red.max() ?? 0,max(histogram.green.max() ?? 0,
                max(histogram.blue.max() ?? 0,histogram.luma.max() ?? 0))))
            Canvas{context,size in
                for i in 1...3{
                    let x=size.width*CGFloat(i)/4
                    var line=Path();line.move(to:CGPoint(x:x,y:0));line.addLine(to:CGPoint(x:x,y:size.height))
                    context.stroke(line,with:.color(.white.opacity(0.09)),lineWidth:0.5)
                }
                func plot(_ data:[UInt32],color:Color,fill:Bool=false){
                    guard data.count==64 else{return}
                    var p=Path()
                    for (i,count) in data.enumerated(){
                        let x=size.width*CGFloat(i)/63
                        let y=size.height*(1-CGFloat(count)/CGFloat(peak))
                        if i==0{p.move(to:CGPoint(x:x,y:y))}else{p.addLine(to:CGPoint(x:x,y:y))}
                    }
                    if fill{
                        p.addLine(to:CGPoint(x:size.width,y:size.height))
                        p.addLine(to:CGPoint(x:0,y:size.height));p.closeSubpath()
                        context.fill(p,with:.color(color.opacity(0.18)))
                    }else{context.stroke(p,with:.color(color.opacity(0.85)),lineWidth:1)}
                }
                plot(histogram.luma,color:.white,fill:true)
                plot(histogram.red,color:Color(red:0.95,green:0.35,blue:0.35))
                plot(histogram.green,color:Color(red:0.3,green:0.84,blue:0.51))
                plot(histogram.blue,color:Color(red:0.35,green:0.61,blue:1))
            }.frame(height:82).background(.black.opacity(0.2),in:RoundedRectangle(cornerRadius:8))
            HStack{
                Text(String(format:"近黑 %.1f%%",histogram.percent(histogram.nearBlack)))
                Spacer()
                Text(String(format:"近白 %.1f%%",histogram.percent(histogram.nearWhite)))
            }.font(.caption.monospacedDigit()).foregroundStyle(.secondary)
            Text(String(format:"任一高值通道 %.1f%% · 显影SDR预览%@ · 非RAW传感器警示",
                histogram.percent(histogram.anyHighChannel),includesFrame ? "含片边":""))
                .font(.caption2).foregroundStyle(.secondary)
        }.padding(12).background(.white.opacity(0.045),in:RoundedRectangle(cornerRadius:15))
            .accessibilityElement(children:.combine)
            .accessibilityIdentifier("native-display-histogram")
    }
}
