// Argentroom — native camera acquisition using AVFoundation. GPL-3.0-or-later.
import AVFoundation
import SwiftUI
import UIKit

final class CameraController: NSObject, ObservableObject, AVCapturePhotoCaptureDelegate {
    let session=AVCaptureSession()
    private let output=AVCapturePhotoOutput()
    private let queue=DispatchQueue(label:"argentroom.apple.camera")
    @Published private(set) var ready=false
    @Published private(set) var status="正在准备相机"
    var onPhoto:((Data)->Void)?
    private var configured=false
    private var captureInFlight=false
    private var wanted=false

    func start() {
        queue.async { self.wanted=true }
        AVCaptureDevice.requestAccess(for:.video){[weak self] allowed in
            guard let self else{return}
            if !allowed {
                DispatchQueue.main.async{self.status="未授权相机"}
                return
            }
            self.queue.async {
                guard self.wanted else{return}
                if !self.configured {
                    self.session.beginConfiguration()
                    self.session.sessionPreset = .photo
                    guard let device=AVCaptureDevice.default(.builtInWideAngleCamera,for:.video,position:.back),
                          let input=try? AVCaptureDeviceInput(device:device),
                          self.session.canAddInput(input),self.session.canAddOutput(self.output)
                    else {
                        self.session.commitConfiguration()
                        DispatchQueue.main.async{self.status="当前设备无法启动相机"}
                        return
                    }
                    self.session.addInput(input);self.session.addOutput(self.output)
                    self.output.maxPhotoQualityPrioritization = .quality
                    self.session.commitConfiguration();self.configured=true
                }
                if !self.session.isRunning {self.session.startRunning()}
                DispatchQueue.main.async{self.ready=self.session.isRunning;self.status=self.ready ? "系统 JPEG 拍摄":"相机未能启动"}
            }
        }
    }
    func stop() { queue.async {[weak self] in
        guard let self else{return}
        self.wanted=false
        if self.session.isRunning{self.session.stopRunning()}
    } }
    func capture() {
        queue.async {[weak self] in
            guard let self,self.session.isRunning,!self.captureInFlight else{return}
            self.captureInFlight=true
            DispatchQueue.main.async{self.ready=false;self.status="拍摄中"}
            let settings=AVCapturePhotoSettings(format:[AVVideoCodecKey:AVVideoCodecType.jpeg])
            settings.photoQualityPrioritization = .quality
            self.output.capturePhoto(with:settings,delegate:self)
        }
    }
    func photoOutput(_ output:AVCapturePhotoOutput,didFinishProcessingPhoto photo:AVCapturePhoto,error:Error?) {
        let data=photo.fileDataRepresentation()
        DispatchQueue.main.async {
            if let data,error==nil{self.onPhoto?(data)}
            else{self.status=error?.localizedDescription ?? "未得到照片"}
        }
    }
    func photoOutput(_ output:AVCapturePhotoOutput,didFinishCaptureFor resolvedSettings:AVCaptureResolvedPhotoSettings,error:Error?) {
        queue.async{[weak self] in
            guard let self else{return}
            self.captureInFlight=false
            DispatchQueue.main.async{self.ready=self.session.isRunning}
        }
    }
}

private final class CameraPreviewUIView:UIView {
    override class var layerClass:AnyClass{AVCaptureVideoPreviewLayer.self}
    var preview:AVCaptureVideoPreviewLayer{layer as! AVCaptureVideoPreviewLayer}
}
private struct NativeFinder:UIViewRepresentable {
    let session:AVCaptureSession
    func makeUIView(context:Context)->CameraPreviewUIView {
        let view=CameraPreviewUIView()
        view.preview.session=session;view.preview.videoGravity = .resizeAspectFill
        return view
    }
    func updateUIView(_ view:CameraPreviewUIView,context:Context){}
}
struct NativeCamera:View {
    @StateObject private var controller=CameraController()
    @Environment(\.dismiss) private var dismiss
    let onCapture:(Data)->Void
    var body:some View {
        ZStack {
            Color.black.ignoresSafeArea()
            NativeFinder(session:controller.session).ignoresSafeArea()
            VStack {
                HStack{
                    Button("关闭",systemImage:"xmark"){dismiss()}.labelStyle(.iconOnly)
                    Spacer()
                    Text(controller.status).font(.caption.monospaced())
                }.padding()
                Spacer()
                Button{controller.capture()}label:{
                    ZStack{Circle().stroke(.white,lineWidth:2).frame(width:76,height:76)
                        Circle().fill(.white).frame(width:64,height:64)}
                }.disabled(!controller.ready).accessibilityLabel("拍摄照片")
                .padding(.bottom,36)
            }.foregroundStyle(.white)
        }.onAppear{
            controller.onPhoto={ data in onCapture(data);dismiss() }
            controller.start()
        }.onDisappear{controller.stop()}
    }
}
