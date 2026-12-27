// Argentroom — native Apple rendering adapter. GPL-3.0-or-later.
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

enum StudioError: LocalizedError {
    case missingAssets, invalidImage, native(String), cancelled, photosDenied
    var errorDescription: String? {
        switch self {
        case .missingAssets: return "未找到内置光谱数据。"
        case .invalidImage: return "无法解码这张照片，或尺寸超出当前支持范围。"
        case .native(let message): return "显影失败：\(message)"
        case .cancelled: return "已取消显影。"
        case .photosDenied: return "尚未允许将新照片添加到相册。"
        }
    }
}

/// The first Apple route deliberately converts OS-decoded imagery into labelled SDR sRGB.
/// The original imported data stays untouched; RAW/HDR and wide-gamut export are follow-up routes.
struct Raster: Sendable {
    let pixels: Data
    let width: Int
    let height: Int
    var image: CGImage? {
        guard let provider = CGDataProvider(data: pixels as CFData),
              let cs = CGColorSpace(name: CGColorSpace.sRGB) else { return nil }
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32,
                       bytesPerRow: width * 4, space: cs,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue)
                           .union(.byteOrder32Big),
                       provider: provider, decode: nil, shouldInterpolate: true,
                       intent: .relativeColorimetric)
    }

    static func decode(_ data: Data, pixelCeiling: Int, edgeCeiling: Int) throws -> Raster {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil),
              let props = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any],
              let w = props[kCGImagePropertyPixelWidth] as? Int,
              let h = props[kCGImagePropertyPixelHeight] as? Int,
              w > 0, h > 0, pixelCeiling > 0, edgeCeiling > 0 else { throw StudioError.invalidImage }
        let ratio = min(1, sqrt(Double(pixelCeiling) / (Double(w) * Double(h))),
                        Double(edgeCeiling) / Double(max(w,h)))
        let maxEdge = max(1, Int((Double(max(w,h)) * ratio).rounded(.down)))
        let settings: [CFString: Any] = [
            kCGImageSourceCreateThumbnailFromImageAlways: true,
            kCGImageSourceCreateThumbnailWithTransform: true,
            kCGImageSourceThumbnailMaxPixelSize: maxEdge,
            kCGImageSourceShouldCacheImmediately: true
        ]
        guard let cg = CGImageSourceCreateThumbnailAtIndex(source, 0, settings as CFDictionary) else {
            throw StudioError.invalidImage
        }
        return try fromCGImage(cg)
    }

    static func fromCGImage(_ cg: CGImage) throws -> Raster {
        let w = cg.width, h = cg.height
        guard w > 0, h > 0, Int64(w)*Int64(h) <= 24_000_000,
              let cs = CGColorSpace(name: CGColorSpace.sRGB) else { throw StudioError.invalidImage }
        var bytes = Data(count: w*h*4)
        let ok = bytes.withUnsafeMutableBytes { raw -> Bool in
            let layout = CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue)
                .union(.byteOrder32Big)
            guard let context = CGContext(data: raw.baseAddress, width: w, height: h,
                                          bitsPerComponent: 8, bytesPerRow: w*4, space: cs,
                                          bitmapInfo: layout.rawValue) else { return false }
            context.setFillColor(CGColor(gray: 0, alpha: 1))
            context.fill(CGRect(x: 0, y: 0, width: CGFloat(w),height: CGFloat(h)))
            context.draw(cg, in: CGRect(x: 0, y: 0, width: CGFloat(w),height: CGFloat(h)))
            return true
        }
        guard ok else { throw StudioError.invalidImage }
        return Raster(pixels: bytes, width: w, height: h)
    }

    func jpeg() throws -> Data {
        guard let image else { throw StudioError.invalidImage }
        let out = NSMutableData()
        guard let destination = CGImageDestinationCreateWithData(out, UTType.jpeg.identifier as CFString, 1, nil)
        else { throw StudioError.invalidImage }
        CGImageDestinationAddImage(destination,image,[
            kCGImageDestinationLossyCompressionQuality: 0.96
        ] as CFDictionary)
        guard CGImageDestinationFinalize(destination) else { throw StudioError.invalidImage }
        return out as Data
    }

    /// A generated, labelled colour/wedge fixture, not a photograph or substitute for a sensor.
    static func sampleChart() -> Raster {
        let w = 864, h = 576
        let swatches: [(UInt8,UInt8,UInt8)] = [(221,45,38),(25,122,75),(32,89,180),(239,181,68),
            (163,77,154),(24,170,183),(246,246,245),(107,102,98),(16,20,22)]
        var bytes = Data(count:w*h*4)
        bytes.withUnsafeMutableBytes { (raw: UnsafeMutableRawBufferPointer) in
            guard let p = raw.bindMemory(to: UInt8.self).baseAddress else { return }
            for y in 0..<h { for x in 0..<w {
                let i=(y*w+x)*4
                if y < h*2/3 {
                    let c=swatches[min(8,(y/(h/3))*3+x/(w/3))]
                    p[i]=c.0;p[i+1]=c.1;p[i+2]=c.2
                } else {
                    let v=UInt8(x*255/(w-1))
                    p[i]=v;p[i+1]=v;p[i+2]=v
                }
                p[i+3]=255
            }}
        }
        return Raster(pixels:bytes,width:w,height:h)
    }
}

struct Recipe: Equatable, Codable, Sendable {
    var film = "fujifilm_velvia_100"
    var filmEV = 0.0
    var paperEV = 0.0
    var halo = 1.0
    var headroom = 4.0
    var fast = true
    var grain = false
    var autoExposure = true
}

final class CancellationFlag: @unchecked Sendable {
    let pointer = ar_cancel_create()
    func stop() { ar_cancel_request(pointer) }
    deinit { ar_cancel_destroy(pointer) }
}

actor NativeRenderer {
    private let context: OpaquePointer
    init(directory: URL) throws {
        guard let ptr = directory.path.withCString({ ar_create($0) }) else {
            throw StudioError.native(String(cString: ar_last_error()))
        }
        context=ptr
    }
    deinit { ar_destroy(context) }

    nonisolated func render(_ input: Raster, recipe: Recipe) async throws -> Raster {
        let flag = CancellationFlag()
        return try await withTaskCancellationHandler(operation: {
            try Task.checkCancellation()
            return try await self.renderNow(input, recipe: recipe, flag: flag)
        }, onCancel: { flag.stop() })
    }

    private func renderNow(_ input: Raster, recipe: Recipe, flag: CancellationFlag) throws -> Raster {
        var opts = AROptions()
        ar_default_options(&opts)
        opts.film_ev=Float(recipe.filmEV)
        opts.print_ev=Float(recipe.paperEV)
        opts.halation_amount=Float(recipe.halo)
        opts.headroom_ev=Float(recipe.headroom)
        opts.fast=recipe.fast ? 1:0
        opts.grain=recipe.grain ? 1:0
        opts.auto_exposure=recipe.autoExposure ? 1:0
        var image = ARImage()
        let result = recipe.film.withCString { film in
            opts.film_id=film
            return input.pixels.withUnsafeBytes { raw in
                ar_render(context,raw.bindMemory(to: UInt8.self).baseAddress,input.pixels.count,
                          Int32(input.width),Int32(input.height),&opts,flag.pointer,&image)
            }
        }
        defer { ar_image_free(&image) }
        if result == 7 { throw CancellationError() }
        guard result == 0,let p=image.rgba,image.width>0,image.height>0 else {
            throw StudioError.native(String(cString:ar_last_error()))
        }
        return Raster(pixels:Data(bytes:p,count:image.byte_count),width:Int(image.width),height:Int(image.height))
    }
}
