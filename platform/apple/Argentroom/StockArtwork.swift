// Reuse the exact approved original and new flat packaging artwork. Small bounded cache.
import UIKit

@MainActor enum StockArtwork {
    private static let cache:NSCache<NSString,UIImage> = {
        let c=NSCache<NSString,UIImage>();c.totalCostLimit=4*1024*1024;c.countLimit=150;return c
    }()
    private static let aliases=["kodak_portra_800_push1":"kodak_portra_800","kodak_portra_800_push2":"kodak_portra_800"]
    static func image(_ id:String,bundle:Bundle = .main)->UIImage?{
        let source=aliases[id] ?? id
        // The bundled source is immutable. Do not use a URL controlled by an imported recipe.
        guard source.count<=100,source.allSatisfy({$0.isASCII && ($0.isLetter || $0.isNumber || $0=="_" || $0=="-")}) else{return nil}
        let key=(bundle.bundleURL.path+":"+source) as NSString
        if let prior=cache.object(forKey:key){return prior}
        let url=bundle.url(forResource:source,withExtension:"webp",subdirectory:"covers")
            ?? bundle.url(forResource:source,withExtension:"webp",subdirectory:"package-studies")
        guard let url,let art=UIImage(contentsOfFile:url.path) else{return nil}
        let cost=art.cgImage.map{$0.bytesPerRow*$0.height} ?? 64*1024
        cache.setObject(art,forKey:key,cost:cost)
        return art
    }
}
