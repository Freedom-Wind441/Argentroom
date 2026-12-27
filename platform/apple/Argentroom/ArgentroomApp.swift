// Argentroom — native iPhone/iPad presentation. GPL-3.0-or-later.
import SwiftUI
import PhotosUI
import UIKit

@main
struct ArgentroomApp: App {
    var body:some Scene { WindowGroup { StudioView() } }
}
struct StudioView:View {
    @StateObject private var studio=StudioModel()
    @State private var photo:PhotosPickerItem?
    @State private var camera=false
    @State private var comparing=false
    @State private var findFilm=""
    @State private var maxPixels=12_000_000
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    private let accent=Color(red:0.96,green:0.71,blue:0.39)

    private var stocks:[FilmStock]{
        let q=findFilm.trimmingCharacters(in:.whitespacesAndNewlines)
        if q.isEmpty{return studio.films}
        return studio.films.filter{$0.name.localizedCaseInsensitiveContains(q)||$0.id.localizedCaseInsensitiveContains(q)||String($0.iso ?? 0).contains(q)}
    }
    var body:some View {
        NavigationStack {
            GeometryReader{geo in
                let wide=geo.size.width>760 && geo.size.height>440
                if wide {
                    HStack(spacing:16){
                        preview.frame(maxWidth:.infinity,maxHeight:.infinity)
                        Divider()
                        ScrollView{controls.padding(.horizontal,6)}.frame(width: min(360,geo.size.width*0.40))
                    }.padding(16)
                } else {
                    VStack(spacing:8){
                        preview.frame(maxWidth:.infinity,maxHeight:.infinity)
                        ScrollView{controls.padding(.horizontal,12).padding(.bottom,12)}
                            .frame(maxHeight:max(176,geo.size.height*0.42))
                    }.padding(.horizontal,10)
                }
            }
            .navigationTitle("Argentroom")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar{
                ToolbarItemGroup(placement:.topBarLeading){
                    PhotosPicker(selection:$photo,matching:.images,preferredItemEncoding:.current){
                        Label("导入照片",systemImage:"photo.on.rectangle.angled")
                    }.disabled(studio.exporting)
                    Button{camera=true}label:{Image(systemName:"camera")}.accessibilityLabel("拍摄")
                        .disabled(studio.exporting || !UIImagePickerController.isSourceTypeAvailable(.camera))
                }
                ToolbarItem(placement:.topBarTrailing){
                    Button{studio.export(maxPixels:maxPixels)}label:{Label("出片",systemImage:"square.and.arrow.up")}
                        .disabled(!studio.canExport)
                }
            }
            .fullScreenCover(isPresented:$camera){NativeCamera{studio.open($0)}}
            .onChange(of:photo){_,item in
                guard let item else{return}
                Task{
                    do { if let data=try await item.loadTransferable(type:Data.self){studio.open(data)} }
                    catch{studio.error=error.localizedDescription}
                }
            }
            .alert("Argentroom",isPresented:Binding(get:{studio.error != nil},set:{if !$0{studio.error=nil}})){
                Button("好"){studio.error=nil}
            }message:{Text(studio.error ?? "")}
        }.tint(accent).preferredColorScheme(.dark)
    }
    private var preview:some View {
        VStack(spacing:10) {
            HStack{
                Text("DARKROOM").font(.caption2.monospaced().weight(.semibold)).tracking(3)
                    .foregroundStyle(accent)
                Spacer()
                if studio.hasPhoto {
                    Button{comparing.toggle()}label:{
                        Label(comparing ? "原片":"显影",systemImage:comparing ? "photo":"circle.lefthalf.filled")
                            .font(.caption.weight(.medium))
                    }.accessibilityLabel(comparing ? "显示显影照片":"显示输入照片")
                }
            }
            ZStack {
                RoundedRectangle(cornerRadius:18).fill(Color.black)
                if let image=(comparing ? studio.original:studio.developed ?? studio.original) {
                    Image(uiImage:image).resizable().scaledToFit().clipped()
                        .accessibilityLabel(comparing ? "输入照片":"实际光谱显影预览")
                        .transition(.opacity)
                } else {
                    VStack(spacing:14){
                        Image(systemName:"film.stack").font(.system(size:44,weight:.ultraLight)).foregroundStyle(accent)
                        Text("让光成为记忆").font(.title2.weight(.medium))
                        Text("选择一张照片，沿底片与印相的路径显影。").font(.footnote).foregroundStyle(.secondary)
                            .multilineTextAlignment(.center)
                        Button("打开色彩测试图"){studio.openSample()}.buttonStyle(.borderedProminent)
                    }.padding()
                }
            }.clipShape(RoundedRectangle(cornerRadius:18))
            .animation(reduceMotion ? nil:.easeInOut(duration:0.2),value:comparing)
            HStack{
                Text(studio.status).font(.caption.monospacedDigit()).lineLimit(3)
                Spacer()
                if studio.busy{ProgressView().controlSize(.small);Button("取消"){studio.cancel()}.font(.caption)}
            }.accessibilityElement(children:.combine)
            Text(studio.dimensions).font(.caption2.monospacedDigit()).foregroundStyle(.secondary)
                .frame(maxWidth:.infinity,alignment:.leading)
        }
    }
    private var controls:some View {
        VStack(alignment:.leading,spacing:14) {
            HStack{
                Text("胶片").font(.headline)
                Spacer();Text("\(studio.films.count) STOCKS").font(.caption2.monospaced()).foregroundStyle(accent)
            }
            TextField("搜索胶片 / ISO",text:$findFilm).textFieldStyle(.roundedBorder)
                .accessibilityIdentifier("film-search")
            ScrollView(.horizontal,showsIndicators:false){
                LazyHStack(spacing:8){
                    ForEach(stocks){stock in
                        Button{
                            studio.recipe.film=stock.id
                        }label:{
                            VStack(alignment:.leading,spacing:5){
                                Text(stock.name).font(.subheadline.weight(.semibold)).lineLimit(2)
                                Text(stock.iso.map{"ISO \($0)"} ?? "FILM").font(.caption2.monospaced())
                                if stock.experimental{Text("LAB").font(.caption2.weight(.bold)).foregroundStyle(accent)}
                            }.frame(width:132,alignment:.leading).padding(12)
                                .background(studio.recipe.film==stock.id ? accent.opacity(0.22):Color.secondary.opacity(0.12),in:RoundedRectangle(cornerRadius:14))
                                .overlay(RoundedRectangle(cornerRadius:14).stroke(studio.recipe.film==stock.id ? accent:.clear,lineWidth:1))
                        }.buttonStyle(.plain).accessibilityAddTraits(studio.recipe.film==stock.id ? .isSelected:[])
                    }
                }
            }
            VStack(alignment:.leading,spacing:12){
                Text("光与影").font(.headline)
                dial("底片曝光",value:$studio.recipe.filmEV,range:-4...4,suffix:" EV")
                dial("相纸亮度",value:$studio.recipe.paperEV,range:-3...3,suffix:" EV")
                dial("高光光晕",value:$studio.recipe.halo,range:0...4,suffix:"")
                dial("光晕余量",value:$studio.recipe.headroom,range:0...8,suffix:" EV")
                Toggle("自动测光",isOn:$studio.recipe.autoExposure)
                Toggle("胶片颗粒",isOn:$studio.recipe.grain)
            }.padding(14).background(.thinMaterial,in:RoundedRectangle(cornerRadius:18))
            VStack(alignment:.leading,spacing:10){
                Text("出片").font(.headline)
                Picker("显影模式",selection:$studio.recipe.fast){
                    Text("快速").tag(true);Text("精确").tag(false)
                }.pickerStyle(.segmented)
                Picker("像素上限",selection:$maxPixels){
                    Text("3 MP").tag(3_000_000);Text("6 MP").tag(6_000_000);Text("12 MP").tag(12_000_000)
                }.pickerStyle(.segmented)
                Text("当前 Apple 端为本地 CPU 光谱显影、系统 SDR 解码。出片不插值放大；RAW/HDR、完整专业控制及硬件加速待进一步验证。")
                    .font(.caption).foregroundStyle(.secondary)
            }.padding(14).background(.thinMaterial,in:RoundedRectangle(cornerRadius:18))
        }.disabled(studio.exporting)
    }
    private func dial(_ title:String,value:Binding<Double>,range:ClosedRange<Double>,suffix:String)->some View{
        VStack(spacing:3){
            HStack{Text(title).font(.subheadline);Spacer();Text(String(format:"%+.2f",value.wrappedValue)+suffix).font(.caption.monospacedDigit()).foregroundStyle(accent)}
            Slider(value:value,in:range).accessibilityLabel(title)
        }
    }
}
