// Argentroom — editable native Apple studio. GPL-3.0-or-later.
import Foundation
import Combine
import Photos
import UIKit

struct FilmStock: Identifiable, Hashable {
    let id: String
    let name: String
    let group: String
    let iso: Int?
    let order: Int
    let experimental: Bool
}
struct CatalogDocument: Decodable {
    struct Entry: Decodable {
        let name: String
        let kind: String
        let group: String
        let iso: Int?
        let order: Int?
        let experimental: Bool?
    }
    let stocks: [String: Entry]
}
@MainActor
final class StudioModel: ObservableObject {
    @Published var recipe = Recipe() { didSet { if recipe != oldValue { schedulePreview() } } }
    @Published private(set) var films:[FilmStock] = []
    @Published private(set) var original: UIImage?
    @Published private(set) var developed: UIImage?
    @Published private(set) var dimensions=""
    @Published private(set) var status="准备暗房"
    @Published private(set) var busy=false
    @Published private(set) var exporting=false
    @Published var error: String?
    private var sourceData: Data?
    private var sample: Raster?
    private var proxy: Raster?
    private var renderer: NativeRenderer?
    private var revision=UUID()
    private var loadTask: Task<Void,Never>?
    private var previewTask: Task<Void,Never>?
    private var exportTask: Task<Void,Never>?
    var canExport:Bool{proxy != nil && !exporting}
    var hasPhoto:Bool{proxy != nil}

    init(bundle:Bundle = .main) {
        do {
            guard let assets=bundle.resourceURL?.appendingPathComponent("spektra",isDirectory:true),
                  FileManager.default.fileExists(atPath:assets.path) else { throw StudioError.missingAssets }
            let doc=try JSONDecoder().decode(CatalogDocument.self,from:Data(contentsOf:assets.appendingPathComponent("catalog.json")))
            films=doc.stocks.compactMap { id, entry in
                guard entry.kind=="film" else{return nil}
                return FilmStock(id:id,name:entry.name,group:entry.group,iso:entry.iso,order:entry.order ?? 0,experimental:entry.experimental ?? false)
            }.sorted{($0.group,$0.order,$0.name)<($1.group,$1.order,$1.name)}
            renderer=try NativeRenderer(directory:assets)
            status="选择照片开始"
        } catch { self.error=error.localizedDescription;status="引擎不可用" }
    }

    func open(_ data:Data) {
        guard !exporting else{return}
        loadTask?.cancel();previewTask?.cancel()
        let token=UUID();revision=token
        status="正在读取 · 系统色彩解码";busy=true
        sourceData=nil;sample=nil;proxy=nil;original=nil;developed=nil
        loadTask=Task {
            do {
                let r=try await Task.detached(priority:.userInitiated){
                    try Raster.decode(data,pixelCeiling:2_000_000,edgeCeiling:1400)
                }.value
                try Task.checkCancellation()
                guard revision==token else{return}
                sourceData=data;proxy=r
                if let cg=r.image{original=UIImage(cgImage:cg)}
                dimensions="预览 \(r.width) × \(r.height) · SDR"
                schedulePreview()
            } catch is CancellationError {} catch {
                guard revision==token else{return}
                busy=false;status="读取失败";self.error=error.localizedDescription
            }
        }
    }
    func openSample() {
        guard !exporting else{return}
        loadTask?.cancel();previewTask?.cancel();revision=UUID()
        let r=Raster.sampleChart()
        sourceData=nil;sample=r;proxy=r;developed=nil
        if let cg=r.image{original=UIImage(cgImage:cg)}
        dimensions="色彩测试图 · \(r.width) × \(r.height)"
        schedulePreview()
    }
    func schedulePreview() {
        guard let proxy,let renderer,!exporting else{return}
        previewTask?.cancel()
        let token=revision;let target=recipe
        busy=true;status="光谱显影 · \(target.fast ? "Fast":"Exact") · CPU"
        previewTask=Task {
            do {
                try await Task.sleep(nanoseconds:160_000_000)
                let r=try await renderer.render(proxy,recipe:target)
                try Task.checkCancellation()
                guard token==revision,target==recipe else{return}
                if let cg=r.image{developed=UIImage(cgImage:cg)}
                busy=false;status="显影完成 · \(r.width) × \(r.height)"
            } catch is CancellationError {} catch {
                guard token==revision,target==recipe else{return}
                busy=false;status="显影失败";self.error=error.localizedDescription
            }
        }
    }
    func export(maxPixels:Int) {
        guard canExport,let renderer else{return}
        previewTask?.cancel()
        let data=sourceData;let demo=sample;let target=recipe
        exporting=true;busy=true;status="读取出片尺寸"
        exportTask=Task {
            do {
                let r=try await Task.detached(priority:.userInitiated){() throws -> Raster in
                    if let data{return try Raster.decode(data,pixelCeiling:maxPixels,edgeCeiling:9000)}
                    if let demo{return demo}
                    throw StudioError.invalidImage
                }.value
                try Task.checkCancellation()
                status="光谱显影 · \(r.width) × \(r.height) · \(target.fast ? "Fast":"Exact")"
                let result=try await renderer.render(r,recipe:target)
                try Task.checkCancellation()
                let jpeg=try await Task.detached{try result.jpeg()}.value
                try Task.checkCancellation()
                let access=await PHPhotoLibrary.requestAuthorization(for:.addOnly)
                guard access == .authorized || access == .limited else{throw StudioError.photosDenied}
                try Task.checkCancellation()
                status="保存新照片"
                try await PHPhotoLibrary.shared().performChanges {
                    PHAssetCreationRequest.forAsset().addResource(with:.photo,data:jpeg,options:nil)
                }
                exporting=false;busy=false;status="已保存 \(result.width) × \(result.height) 到相册"
            } catch is CancellationError {
                exporting=false;busy=false;status="已取消出片"
            } catch {
                exporting=false;busy=false;status="出片失败";self.error=error.localizedDescription
            }
        }
    }
    func cancel() {
        if exporting { exportTask?.cancel() } else { previewTask?.cancel();busy=false;status="已暂停显影" }
    }
}
