// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

/// The same availability gate controls both the visible shutter and the
/// serialized capture request. Running alone is not sufficient: iPad
/// multitasking, another camera client, or backgrounding may interrupt it.
struct CameraSessionGate:Equatable {
    let wanted:Bool
    let running:Bool
    let interrupted:Bool
    let capturePending:Bool
    let exposurePending:Bool
    let runtimeFailure:Bool
    var operable:Bool{wanted && running && !interrupted && !runtimeFailure && !capturePending && !exposurePending}
    var mayStart:Bool{wanted && !running && !interrupted && !runtimeFailure && !capturePending && !exposurePending}
    var mayRetry:Bool{wanted && !interrupted && (runtimeFailure || !running) && !capturePending && !exposurePending}
}

/// A maximum is only a request. Actual dimensions come from the callback,
/// and the decoded source independently identifies its effective pixels.
struct CameraPhotoSize:Codable,Hashable,Identifiable,Sendable{
    let width:Int32
    let height:Int32
    var id:String{"\(width)x\(height)"}
    var valid:Bool{width>0 && height>0 && width<=32768 && height<=32768 && pixels<=268_435_456}
    var pixels:Int64{Int64(width)*Int64(height)}
    var label:String{"\(String(format:"%.1f",Double(pixels)/1_000_000)) MP"}
    var exact:String{"\(width) × \(height)"}
    func fits(_ limit:CameraPhotoSize)->Bool{valid && limit.valid && width<=limit.width && height<=limit.height}
    static func allowed(_ advertised:[Self],output:Self?)->[Self]{
        guard let output,output.valid else{return []}
        return Array(Set(advertised.filter{$0.fits(output)})).sorted{
            if $0.pixels != $1.pixels{return $0.pixels<$1.pixels}
            if $0.width != $1.width{return $0.width<$1.width}
            return $0.height<$1.height
        }
    }
    static func validValue(_ value:Self)->Self?{value.valid ? value:nil}
}

struct CameraExposureRange:Equatable,Sendable{
    let minimum:Float
    let maximum:Float
    let current:Float
    init?(minimum:Float,maximum:Float,current:Float){
        guard minimum.isFinite,maximum.isFinite,current.isFinite,minimum<maximum,
              current>=minimum-0.001,current<=maximum+0.001 else{return nil}
        self.minimum=minimum;self.maximum=maximum
        self.current=min(maximum,max(minimum,current))
    }
    func clamped(_ value:Float)->Float?{
        guard value.isFinite else{return nil}
        return min(maximum,max(minimum,value))
    }
    func step(_ direction:Int)->Float?{
        guard direction == -1 || direction == 1 else{return nil}
        return clamped(current+Float(direction)/3)
    }
    var canDecrease:Bool{current>minimum+0.0001}
    var canIncrease:Bool{current<maximum-0.0001}
    static func label(_ value:Float)->String{
        // Avoid an optical "-0.0" for a near-zero reported target.
        String(format:"%+.1f EV",abs(value)<0.05 ? 0:value)
    }
}

/// Backwards-compatible optional fields in the original's durable receipt.
/// Neither a requested limit nor an AE target proves the sensor's actual
/// exposure or decoded resolution. `resolved` is only the OS callback.
struct CameraCaptureEvidence:Codable,Equatable,Sendable{
    let requestedMaximum:CameraPhotoSize?
    let resolved:CameraPhotoSize?
    let exposureTarget:Float?
    var valid:Bool{
        (requestedMaximum?.valid ?? true) && (resolved?.valid ?? true) && (exposureTarget?.isFinite ?? true)
    }
    var description:String{
        var parts=[String]()
        if let requestedMaximum{parts.append("请求上限 \(requestedMaximum.exact)")}
        if let resolved{parts.append("相机实际回调 \(resolved.exact)")}
        if let exposureTarget{parts.append("拍摄测光补偿 \(CameraExposureRange.label(exposureTarget))")}
        return parts.joined(separator:" · ")
    }
}
