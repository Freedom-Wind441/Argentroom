// SPDX-License-Identifier: GPL-3.0-or-later
// Real low-resolution native contact proofs; no mock/LUT illustrations.
import SwiftUI
import UIKit

struct StudioContactRequest:Equatable,Sendable {
    let source:UUID
    let recipe:Recipe
    let stocks:[String]
}
struct StudioContactProof:Identifiable {
    let stock:FilmStock
    let image:UIImage?
    let width:Int
    let height:Int
    let paper:String
    let failure:String?
    var id:String{stock.id}
}

struct StudioContactSheet:View {
    @ObservedObject var studio:StudioModel
    @Environment(\.dismiss) private var dismiss
    @Environment(\.dynamicTypeSize) private var dynamicType
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @State private var selected:[String]=[]
    @State private var results:[String:StudioContactProof]=[:]
    @State private var resultRequest:StudioContactRequest?
    @State private var draft:[String]=[]
    @State private var staged:String?
    @State private var initialized=false
    @State private var running=false
    @State private var choosing=false
    @State private var query=""
    @State private var compareProofs=true
    @State private var splitFraction=0.5
    private let accent=Color(red:0.96,green:0.71,blue:0.39)
    private let background=Color(red:0.052,green:0.049,blue:0.047)
    private var request:StudioContactRequest{
        StudioContactRequest(source:studio.photoIdentity,recipe:studio.recipe,stocks:selected)
    }
    private var films:[FilmStock]{selected.compactMap{id in studio.films.first{$0.id==id}}}
    private var currentResults:[String:StudioContactProof]{resultRequest==request ? results:[:]}
    private var chosenReady:Bool {staged.flatMap{currentResults[$0]?.image} != nil}
    private func editStocks(){draft=selected;query="";choosing=true}
    var body:some View{
        NavigationStack{
            GeometryReader{space in
                let layout=StudioContactLayout.resolve(width:Double(space.size.width),height:Double(space.size.height),accessibility:dynamicType.isAccessibilitySize)
                ScrollView{
                    VStack(alignment:.leading,spacing:18){
                        header
                        if films.isEmpty{
                            ContentUnavailableView("还没有选择试片",systemImage:"film",description:Text("选取最多 6 款胶片，在同一张照片上真实显影对比。"))
                        }else if layout.split{
                            HStack(alignment:.top,spacing:24){
                                let available=max(1,min(1220,space.size.width-36)-24)
                                focusedProof(height:CGFloat(layout.proofHeight)).frame(width:available*0.55)
                                proofGrid(layout:layout)
                            }
                        }else{
                            if layout.focused{focusedProof(height:CGFloat(layout.proofHeight))}
                            proofGrid(layout:layout)
                        }
                    }.padding(18).frame(maxWidth:1256).frame(maxWidth:.infinity,alignment:.center)
                }.frame(maxWidth:.infinity,maxHeight:.infinity)
            }.frame(maxWidth:.infinity,maxHeight:.infinity)
                .background(background)
                .safeAreaInset(edge:.bottom,spacing:0){
                    Group{
                        if dynamicType.isAccessibilitySize{VStack(alignment:.leading,spacing:8){selectionSummary;applyButton}}
                        else{HStack(spacing:12){selectionSummary;Spacer(minLength:4);applyButton}}
                    }.padding(14).frame(maxWidth:760).frame(maxWidth:.infinity).background(.regularMaterial)
                }
                .navigationTitle("胶片试片台").navigationBarTitleDisplayMode(.inline)
                .toolbar{
                    ToolbarItem(placement:.topBarLeading){Button("关闭"){dismiss()}.accessibilityIdentifier("close-contact-sheet")}
                    ToolbarItem(placement:.topBarTrailing){Button("选胶片",systemImage:"slider.horizontal.3"){editStocks()}.accessibilityIdentifier("choose-contact-stocks")}
                }
        }.tint(accent).preferredColorScheme(.dark)
            .onAppear{if !initialized{initialized=true;selected=studio.contactSheetDefaults;staged=studio.recipe.film}}
            .task(id:request){
                let captured=request
                resultRequest=captured;results=[:];running = !captured.stocks.isEmpty
                await studio.buildContactProofs(captured){proof in
                    guard captured==request,!Task.isCancelled else{return}
                    results[proof.id]=proof
                }
                if captured==request{running=false}
            }
            .sheet(isPresented:$choosing){stockPicker}
    }
    private func proofGrid(layout:StudioContactLayout)->some View{
        VStack(alignment:.leading,spacing:10){
            HStack{
                Text("胶片接触印样").font(.headline.weight(.medium))
                Spacer(minLength:6)
                Text("\(films.count) 款").font(.caption.monospacedDigit()).foregroundStyle(.secondary)
            }.padding(.horizontal,3)
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(minimum:0),spacing:12,alignment:.top),count:layout.columns),alignment:.center,spacing:12){
                ForEach(films){stock in tile(stock)}
            }
        }.frame(maxWidth:.infinity,alignment:.leading)
    }
    /// An optically truthful focus viewer: both sides reuse the exact same published,
    /// same-source low-resolution proofs. The split is only a display mask; it neither
    /// requests a new render nor edits the staged/active recipe. The ordinary native
    /// zoom viewport preserves framing when changing between identical proof geometries.
    private func focusedProof(height:CGFloat)->some View{
        let focused=staged.flatMap{currentResults[$0]}
        let original=currentResults[studio.recipe.film]
        let canCompare=staged != studio.recipe.film && focused?.width==original?.width && focused?.height==original?.height && PhotoViewport.compatible(focused?.image,original?.image)
        let comparison=compareProofs && canCompare
        return VStack(alignment:.leading,spacing:12){
            HStack(alignment:.top,spacing:12){
                VStack(alignment:.leading,spacing:4){
                    Text("PROOF / LOUPE").font(.caption.monospaced().weight(.medium)).tracking(2).foregroundStyle(accent)
                    Text(focused?.stock.name ?? staged.flatMap{id in studio.films.first{$0.id==id}?.name} ?? "选择一张试片")
                        .font(.title2.weight(.medium)).accessibilityIdentifier("contact-proof-title")
                    if let focused,focused.image != nil{
                        Text("\(focused.width) × \(focused.height) · \(focused.paper)")
                            .font(.footnote.monospacedDigit()).foregroundStyle(.secondary)
                    }
                }.layoutPriority(1)
                Spacer(minLength:2)
                if canCompare{
                    Button{compareProofs.toggle()}label:{Label(comparison ? "单图":"分割对照",systemImage:comparison ? "rectangle":"rectangle.split.2x1")
                        .font(.footnote.weight(.medium)).frame(minHeight:44)}
                        .buttonStyle(.bordered).accessibilityIdentifier("contact-compare-toggle")
                }
            }
            ZStack{
                Color.black
                if let image=focused?.image{
                    PhotoViewport(image:image,identity:studio.photoIdentity,
                        accessibilityTitle:comparison ? "左侧当前胶片，右侧待应用试片":"待应用真实胶片试片",
                        reference:comparison ? original?.image:nil,splitFraction:splitFraction)
                }else if let failure=focused?.failure{
                    ContentUnavailableView("试片不可用",systemImage:"exclamationmark.triangle",description:Text(failure))
                }else{
                    VStack(spacing:8){ProgressView();Text("等待真实显影").font(.footnote).foregroundStyle(.secondary)}
                }
            }.frame(height:height).clipShape(RoundedRectangle(cornerRadius:16))
                .overlay(RoundedRectangle(cornerRadius:16).strokeBorder(.white.opacity(0.09),lineWidth:1))
            if comparison{
                HStack(spacing:10){
                    Text("当前胶片").font(.caption.weight(.medium)).foregroundStyle(.secondary)
                    Slider(value:$splitFraction,in:0...1).accessibilityIdentifier("contact-proof-wipe")
                        .accessibilityLabel("当前胶片与待应用试片分割位置")
                        .accessibilityValue("\(Int(splitFraction*100))%")
                    Text("待应用").font(.caption.weight(.medium)).foregroundStyle(accent)
                }.frame(minHeight:44)
            }else{
                Text(canCompare ? "可双指缩放、拖动检视；切换分割对照以比较当前胶片。":"可双指缩放、拖动检视。当前试片不更改原配方。")
                    .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal:false,vertical:true)
            }
        }.padding(16).frame(maxWidth:.infinity,alignment:.leading)
            .background(.regularMaterial,in:RoundedRectangle(cornerRadius:20))
    }
    private var selectionSummary:some View{
        VStack(alignment:.leading,spacing:3){
            Text(staged.flatMap{id in studio.films.first{$0.id==id}?.name} ?? "选择一张试片")
                .font(.subheadline.weight(.semibold)).lineLimit(2)
            Text("原编辑和工程未改变").font(.caption2).foregroundStyle(.secondary)
        }.layoutPriority(1)
    }
    private var applyButton:some View{
        Button{
            if let staged,chosenReady,studio.applyContactStock(staged,request:request){dismiss()}
        }label:{Label("应用胶片",systemImage:"checkmark").font(.subheadline.weight(.semibold)).frame(minHeight:44)}
            .buttonStyle(.borderedProminent).tint(accent).foregroundStyle(.black)
            .disabled(!chosenReady || !studio.canBuildContactSheet).accessibilityIdentifier("apply-contact-stock")
    }
    private var header:some View{
        VStack(alignment:.leading,spacing:9){
            HStack{
                Text("CONTACT / DARKROOM").font(.caption.monospaced().weight(.medium)).tracking(2).foregroundStyle(accent)
                Spacer()
                Text(studio.contactSourceLabel).font(.caption.monospacedDigit()).foregroundStyle(.secondary)
            }
            Text("同一束光，不同的底片").font(.title2.weight(.semibold))
            Text("当前胶片："+(studio.currentFilm?.name ?? studio.recipe.film)).font(.caption.weight(.medium)).foregroundStyle(accent)
                .accessibilityIdentifier("contact-original-film")
            Text("同一原片、裁切、输入校准与影调，使用当前 \(studio.recipe.fast ? "Fast":"Exact") 光谱渲染。试片不含片边，颗粒细节以最终出片为准。")
                .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal:false,vertical:true)
            HStack(spacing:8){
                if running{ProgressView().controlSize(.small)}
                Text("试片 \(currentResults.count) / \(selected.count) · \(currentResults.values.filter{$0.image != nil}.count) 成功").font(.caption.monospacedDigit())
                    .accessibilityIdentifier("contact-progress")
                Spacer()
                Button("调整胶片组合"){editStocks()}.font(.caption.weight(.medium)).frame(minHeight:44)
            }
            if !selected.isEmpty{ProgressView(value:Double(currentResults.count),total:Double(selected.count)).tint(accent)}
        }.padding(15).frame(maxWidth:.infinity,alignment:.leading)
            .background(.regularMaterial,in:RoundedRectangle(cornerRadius:21))
    }
    private func tile(_ stock:FilmStock)->some View{
        let proof=currentResults[stock.id],chosen=staged==stock.id
        return Button{
            if proof?.image != nil{staged=stock.id}
        }label:{
            VStack(alignment:.leading,spacing:8){
                ZStack{
                    Color.black
                    if let image=proof?.image{
                        Image(uiImage:image).resizable().aspectRatio(contentMode:.fit).padding(3).accessibilityHidden(true)
                    }else if let failure=proof?.failure{
                        VStack(spacing:7){Image(systemName:"exclamationmark.triangle");Text(failure).font(.caption).lineLimit(3)}
                            .foregroundStyle(.secondary).padding(9)
                    }else{
                        VStack(spacing:7){ProgressView().controlSize(.small);Text("等待真实显影").font(.caption2).foregroundStyle(.secondary)}
                    }
                }.aspectRatio(4.0/3.0,contentMode:.fit).clipShape(RoundedRectangle(cornerRadius:11))
                HStack(alignment:.top,spacing:5){
                    VStack(alignment:.leading,spacing:3){
                        Text(stock.name).font(.subheadline.weight(.medium)).lineLimit(2).foregroundStyle(.primary)
                        Text(proof?.paper ?? (stock.positive ? "反转片 · 直接扫描":"真实印相路径")).font(.caption2).foregroundStyle(.secondary).lineLimit(2)
                    }.layoutPriority(1)
                    Spacer(minLength:2)
                    if chosen{Image(systemName:"checkmark.circle.fill").foregroundStyle(accent)}
                    else if studio.recipe.film==stock.id{Image(systemName:"circle.dotted").foregroundStyle(.secondary)}
                }
                if let proof,proof.image != nil{
                    Text("\(proof.width) × \(proof.height) · 真实试片").font(.caption2.monospacedDigit()).foregroundStyle(.secondary)
                }else{Text(stock.experimental ? "实验胶片":"胶片").font(.caption2).foregroundStyle(.secondary)}
            }.padding(9).frame(maxWidth:.infinity,alignment:.leading)
                .background(.regularMaterial,in:RoundedRectangle(cornerRadius:17))
                .overlay(RoundedRectangle(cornerRadius:17).stroke(chosen ? accent:Color.white.opacity(0.08),lineWidth:chosen ? 1.5:1))
                .contentShape(RoundedRectangle(cornerRadius:17))
        }.buttonStyle(DarkroomPressStyle()).disabled(proof?.image==nil)
            .accessibilityIdentifier("contact-stock."+stock.id)
            .accessibilityLabel(stock.name+(proof?.image==nil ? "，等待真实显影":"，真实试片可选择"))
            .accessibilityAddTraits(chosen ? .isSelected:[])
            .animation(reduceMotion ? nil:.easeOut(duration:0.18),value:chosen)
    }
    private var stockPicker:some View{
        NavigationStack{
            List{
                Section{Text("已选 \(draft.count) / 6。确认组合后才重新生成试片；原配方不受预览影响。")
                    .font(.caption).foregroundStyle(.secondary)}
                ForEach(studio.films.filter{query.isEmpty||$0.name.localizedCaseInsensitiveContains(query)||$0.id.localizedCaseInsensitiveContains(query)}){stock in
                    let included=draft.contains(stock.id)
                    Button{
                        var list=draft
                        if included{list.removeAll{$0==stock.id}}
                        else if list.count<6{list.append(stock.id)}
                        draft=list
                    }label:{
                        HStack{
                            VStack(alignment:.leading,spacing:3){Text(stock.name).foregroundStyle(.primary);Text(stock.group).font(.caption2).foregroundStyle(.secondary)}
                            Spacer()
                            Image(systemName:included ? "checkmark.circle.fill":"circle").foregroundStyle(included ? accent:Color.secondary)
                        }.frame(minHeight:44)
                    }.buttonStyle(.plain).disabled(!included&&draft.count>=6).accessibilityAddTraits(included ? .isSelected:[])
                }
            }.navigationTitle("选择试片")
                .searchable(text:$query,prompt:"搜索胶片")
                .toolbar{
                    ToolbarItem(placement:.topBarLeading){Button("取消"){choosing=false}}
                    ToolbarItem(placement:.topBarTrailing){Button("完成"){
                        selected=draft;if let staged,!selected.contains(staged){self.staged=nil};choosing=false
                    }.accessibilityIdentifier("confirm-contact-stocks")}
                }
        }.tint(accent)
    }
}
