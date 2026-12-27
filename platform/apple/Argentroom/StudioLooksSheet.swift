// Native iOS/iPadOS personal looks library. Applying only changes film recipe.
import SwiftUI

struct StudioLooksSheet:View{
    @ObservedObject var studio:StudioModel
    @Environment(\.dismiss) private var dismiss
    @State private var newName=""
    @State private var confirmDelete:StudioLook?
    @State private var savedPulse=0
    private let accent=Color(red:0.96,green:0.71,blue:0.39)
    var body:some View{
        NavigationStack{
            List{
                Section{
                    VStack(alignment:.leading,spacing:8){
                        Text("把此刻的色彩留下").font(.title3.weight(.semibold))
                        Text("只保存光谱显影参数；不包含照片、相机信息或裁切。可随时在另一张照片上使用，也能撤销。")
                            .font(.footnote).foregroundStyle(.secondary)
                        Text(studio.currentFilm?.name ?? studio.recipe.film)
                            .font(.subheadline.weight(.medium)).foregroundStyle(accent)
                        TextField("给配方起个名字",text:$newName).textFieldStyle(.roundedBorder)
                            .accessibilityIdentifier("new-look-name")
                            .submitLabel(.done)
                            .onSubmit{save()}
                        Button{save()}label:{
                            Label("保存当前配方",systemImage:"bookmark.fill").frame(maxWidth:.infinity,minHeight:40)
                        }.buttonStyle(.borderedProminent)
                          .disabled(!studio.lookStoreWritable || newName.trimmingCharacters(in:.whitespacesAndNewlines).isEmpty || studio.exporting)
                          .accessibilityIdentifier("save-personal-look")
                    }.padding(.vertical,4)
                }
                if let error=studio.lookError{
                    Section{
                        Label(error,systemImage:"exclamationmark.triangle").font(.footnote).foregroundStyle(.secondary)
                    }
                }
                Section("我的配方 · \(studio.looks.count)"){
                    if studio.looks.isEmpty{
                        ContentUnavailableView("还没有个人配方",systemImage:"bookmark",description:Text("保存一次满意的显影，就能在这里快速找回。"))
                    }else{
                        ForEach(studio.looks){look in
                            Button{
                                if studio.applyLook(look.id){dismiss()}
                            }label:{
                                HStack(spacing:12){
                                    if let artwork=StockArtwork.image(look.recipe.film){
                                        Image(uiImage:artwork).resizable().aspectRatio(contentMode:.fit).frame(width:64,height:40).accessibilityHidden(true)
                                    }else{Image(systemName:"film").frame(width:54,height:40).foregroundStyle(accent)}
                                    VStack(alignment:.leading,spacing:5){
                                        Text(look.name).font(.headline).foregroundStyle(.primary)
                                        Text(studio.films.first(where:{$0.id==look.recipe.film})?.name ?? look.recipe.film)
                                            .font(.caption).foregroundStyle(.secondary)
                                        Text(String(format:"底片 %+.2f EV  ·  相纸 %+.2f EV",look.recipe.filmEV,look.recipe.paperEV))
                                            .font(.caption2.monospacedDigit()).foregroundStyle(.secondary)
                                    }.layoutPriority(1)
                                    Spacer()
                                    if studio.recipe==look.recipe{Image(systemName:"checkmark.circle.fill").foregroundStyle(accent)}
                                }.padding(.vertical,5)
                            }.buttonStyle(.plain).accessibilityIdentifier("personal-look."+look.id.uuidString)
                                .accessibilityAction(named:Text("删除配方")){confirmDelete=look}
                                .swipeActions(edge:.trailing,allowsFullSwipe:false){
                                    Button("删除",systemImage:"trash",role:.destructive){confirmDelete=look}
                                }
                        }
                    }
                }
            }.navigationTitle("我的配方").navigationBarTitleDisplayMode(.inline)
                .toolbar{ToolbarItem(placement:.topBarTrailing){Button("完成"){dismiss()}}}
                .confirmationDialog("删除这份个人配方？",isPresented:Binding(get:{confirmDelete != nil},set:{if !$0{confirmDelete=nil}}),titleVisibility:.visible,presenting:confirmDelete){item in
                    Button("删除",role:.destructive){studio.removeLook(item.id);confirmDelete=nil}
                    Button("取消",role:.cancel){confirmDelete=nil}
                }
        }.tint(accent).onAppear{studio.refreshLooks()}
            .sensoryFeedback(.success,trigger:savedPulse)
    }
    private func save(){
        if studio.saveLook(newName){newName="";savedPulse += 1}
    }
}
