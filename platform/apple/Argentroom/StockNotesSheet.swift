// Native offline interpretation of the same sourced Android field notes.
import Foundation
import SwiftUI

struct StockFieldNotes:Decodable{
    struct Entry:Decodable{let basis:String;let source:String;let zh:String;let en:String}
    struct Publication:Decodable{let title:String;let url:String}
    struct Note{let entry:Entry;let publication:Publication}
    let schema:Int
    let entries:[String:Entry]
    let sources:[String:Publication]
    static func load(bundle:Bundle)->StockFieldNotes?{
        guard let url=bundle.url(forResource:"stock_field_notes",withExtension:"json"),
              let data=try? Data(contentsOf:url),data.count<262_144,
              let book=try? JSONDecoder().decode(Self.self,from:data),
              book.schema==1 else{return nil}
        return book
    }
    func note(_ id:String)->Note?{
        guard let entry=entries[id],let publication=sources[entry.source] else{return nil}
        return Note(entry:entry,publication:publication)
    }
}
struct StockNotesSheet:View{
    let stock:FilmStock
    let note:StockFieldNotes.Note?
    @Environment(\.dismiss) private var dismiss
    @Environment(\.locale) private var locale
    private var chinese:Bool{locale.language.languageCode?.identifier=="zh"}
    private func basis(_ key:String)->String{
        switch key{
        case "family":return chinese ? "系列参考 · 非单款实测":"Family reference · not stock-specific measurement"
        case "process":return chinese ? "工艺参考 · 非原厂片基":"Process reference · not original film base"
        case "variant":return chinese ? "衍生版本 · 不是独立厂牌":"Derived variant · not an independent stock"
        case "lab":return chinese ? "实验室拟合 · 尚非实测还原":"Film Lab fit · not a measured reproduction"
        default:return chinese ? "历史胶片资料":"Historical stock reference"
        }
    }
    var body:some View{
        NavigationStack{
            ScrollView{
                VStack(alignment:.leading,spacing:18){
                    if let art=StockArtwork.image(stock.id){
                        Image(uiImage:art).resizable().aspectRatio(contentMode:.fit)
                            .frame(maxWidth:260,maxHeight:86).accessibilityHidden(true)
                    }
                    Text(stock.name).font(.largeTitle.weight(.semibold))
                    if let iso=stock.iso{Text("ISO \(iso)").font(.subheadline.monospaced()).foregroundStyle(.secondary)}
                    if let note{
                        Text(basis(note.entry.basis)).font(.caption.weight(.semibold))
                            .foregroundStyle(.orange).accessibilityIdentifier("stock-note-basis")
                        Text(chinese ? note.entry.zh:note.entry.en).font(.body).textSelection(.enabled)
                            .accessibilityIdentifier("stock-note-description")
                        Divider()
                        Text(chinese ? "资料来源":"Source").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                        Text(note.publication.title).font(.subheadline).textSelection(.enabled)
                        if let url=URL(string:note.publication.url),url.scheme=="https"{
                            Link(chinese ? "查看原始资料":"Read source",destination:url)
                                .accessibilityHint(chinese ? "将在系统中打开外部链接":"Opens the system's external link handler")
                        }else{Text(note.publication.url).font(.caption).textSelection(.enabled)}
                    }else{
                        Text(chinese ? "此款暂无可核验简介。":"No verified field note is available.")
                            .foregroundStyle(.secondary)
                    }
                    Text(chinese ? "仅用于了解资料与历史，不代表光谱模拟已经过实物色彩校准。":"Historical context is separate from measured spectral colour accuracy.")
                        .font(.caption).foregroundStyle(.secondary)
                }.frame(maxWidth:620,alignment:.leading).padding(24)
            }.navigationTitle(chinese ? "胶片资料":"Stock notes").navigationBarTitleDisplayMode(.inline)
                .toolbar{ToolbarItem(placement:.confirmationAction){Button(chinese ? "完成":"Done"){dismiss()}.accessibilityIdentifier("stock-note-close")}}
        }
    }
}
