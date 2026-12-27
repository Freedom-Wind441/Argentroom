// Argentroom — physical-lens AVFoundation camera; RAW is never a JPEG alias.
// GPL-3.0-or-later.
import AVFoundation
import SwiftUI
import UIKit

struct CameraLens:Identifiable,Equatable{
    let id:String
    let title:String
}

final class CameraController:NSObject,ObservableObject,AVCapturePhotoCaptureDelegate {
    let session=AVCaptureSession()
    private let output=AVCapturePhotoOutput()
    private let queue=DispatchQueue(label:"argentroom.apple.camera",qos:.userInitiated)
    @Published private(set) var ready=false
    @Published private(set) var status="正在准备相机"
    @Published private(set) var lenses:[CameraLens]=[]
    @Published private(set) var activeLens=""
    @Published private(set) var previewDevice:AVCaptureDevice?
    @Published private(set) var source:CameraSource = .jpeg
    @Published private(set) var rawAvailable=false
    @Published private(set) var proRAWAvailable=false
    @Published private(set) var jpegMegapixels:Int?
    // Main-thread only; cleared when the sheet disappears.
    var onPhoto:((CameraArchiveEntry)->Void)?
    private var devices:[AVCaptureDevice]=[]
    private var input:AVCaptureDeviceInput?
    private var rotation:AVCaptureDevice.RotationCoordinator?
    private var wanted=false
    private var preferredSource:CameraSource = .bayerRAW
    private var activeCaptureSource:CameraSource = .jpeg
    // Some configurations only advertise Bayer while ProRAW is disabled.
    // Remember the true preceding capability per lens for reconfiguration.
    private var bayerSupportedByLens:[String:Bool]=[:]
    private var pendingID:Int64?
    private var pendingSource:CameraSource?
    private var pendingFile:CameraArchiveEntry?
    private var pendingError:String?

    private static func label(_ device:AVCaptureDevice)->String{
        if device.position == .front{return "前置"}
        switch device.deviceType{
        case .builtInUltraWideCamera:return "超广角"
        case .builtInTelephotoCamera:return "长焦"
        default:return "主摄"
        }
    }
    private var bayerFormat:OSType?{
        output.availableRawPhotoPixelFormatTypes.first(where:{AVCapturePhotoOutput.isBayerRAWPixelFormat($0)})
    }
    private var proRAWFormat:OSType?{
        guard output.isAppleProRAWEnabled else{return nil}
        return output.availableRawPhotoPixelFormatTypes.first(where:{AVCapturePhotoOutput.isAppleProRAWPixelFormat($0)})
    }
    private func publishReady(_ message:String?=nil){
        let camera=input?.device
        let running=wanted && session.isRunning && pendingID==nil
        let supported=running && bayerFormat != nil
        if running,let camera,!output.isAppleProRAWEnabled{
            bayerSupportedByLens[camera.uniqueID]=supported
        }
        let selectableBayer=running && (supported || (camera.flatMap{bayerSupportedByLens[$0.uniqueID]} ?? false))
        let proSupported=running && output.isAppleProRAWSupported
        let chosen:CameraSource
        switch preferredSource {
        case .appleProRAW:chosen=proRAWFormat != nil ? .appleProRAW:(supported ? .bayerRAW:.jpeg)
        case .bayerRAW:chosen=supported ? .bayerRAW:.jpeg
        case .jpeg:chosen = .jpeg
        }
        let description:String
        switch chosen{
        case .bayerRAW:description="原生 Bayer RAW · DNG"
        case .appleProRAW:description="Apple ProRAW · 计算摄影线性 DNG"
        case .jpeg:description=supported ? "系统 JPEG":"系统 JPEG · 此镜头无 Bayer RAW"
        }
        if running{activeCaptureSource=chosen}
        let available=devices.map{CameraLens(id:$0.uniqueID,title:Self.label($0))}
        let maximum=output.maxPhotoDimensions
        let mp=maximum.width>0 && maximum.height>0 ? Int((Double(maximum.width)*Double(maximum.height)/1_000_000).rounded()):nil
        DispatchQueue.main.async{[weak self] in
            guard let self else{return}
            self.ready=running;self.rawAvailable=selectableBayer;self.proRAWAvailable=proSupported;self.source=chosen
            self.lenses=available;self.activeLens=camera?.uniqueID ?? ""
            self.previewDevice=camera;self.jpegMegapixels=mp
            self.status=message ?? (running ? description:"相机未能启动")
        }
    }
    func start(){
        queue.async{self.wanted=true}
        AVCaptureDevice.requestAccess(for:.video){[weak self] allowed in
            guard let self else{return}
            self.queue.async{
                guard self.wanted else{return}
                guard allowed else{self.publishReady("未授权相机");return}
                if self.pendingID != nil{return}
                if self.input != nil{
                    if !self.session.isRunning{self.session.startRunning()}
                    self.publishReady();return
                }
                let found=AVCaptureDevice.DiscoverySession(deviceTypes:[.builtInWideAngleCamera,.builtInUltraWideCamera,.builtInTelephotoCamera,.builtInTrueDepthCamera],mediaType:.video,position:.unspecified).devices
                self.devices=found.filter{!$0.isVirtualDevice}.sorted{
                    func rank(_ d:AVCaptureDevice)->Int{
                        if d.position == .front{return 3}
                        if d.deviceType == .builtInUltraWideCamera{return 0}
                        if d.deviceType == .builtInTelephotoCamera{return 2}
                        return 1
                    }
                    return rank($0)<rank($1)
                }
                guard let first=self.devices.first(where:{$0.position == .back && $0.deviceType == .builtInWideAngleCamera}) ?? self.devices.first
                else{self.publishReady("当前设备没有可用的物理相机");return}
                self.configure(first)
            }
        }
    }
    private func configure(_ device:AVCaptureDevice){
        guard wanted,pendingID==nil else{return}
        let replacement:AVCaptureDeviceInput
        do{replacement=try AVCaptureDeviceInput(device:device)}
        catch{publishReady(error.localizedDescription);return}
        if session.isRunning{session.stopRunning()}
        session.beginConfiguration()
        // ProRAW capability is tied to the current input/format. Disable
        // it before removing this input; re-enable only for an explicit
        // preferred ProRAW route after capability discovery on the new lens.
        if output.isAppleProRAWEnabled{output.isAppleProRAWEnabled=false}
        if session.canSetSessionPreset(.photo){session.sessionPreset = .photo}
        let previous=input
        if let previous{session.removeInput(previous)}
        if session.canAddInput(replacement){
            session.addInput(replacement);input=replacement
        }else{
            if let previous,session.canAddInput(previous){session.addInput(previous);input=previous}
            else{input=nil}
            session.commitConfiguration()
            if input != nil{session.startRunning()}
            publishReady("无法切换到该物理镜头")
            return
        }
        if !session.outputs.contains(where:{$0 === output}){
            guard session.canAddOutput(output) else{
                session.removeInput(replacement);input=nil;session.commitConfiguration()
                publishReady("当前镜头不能提供照片输出");return
            }
            session.addOutput(output)
        }
        output.maxPhotoQualityPrioritization = .quality
        session.commitConfiguration()
        // The photo preset may select a different active format at commit.
        // Set a real supported JPEG maximum before startRunning. RAW uses
        // its advertised native Bayer format, not a promised JPEG dimension.
        if let maxSize=device.activeFormat.supportedMaxPhotoDimensions.max(by:{
            Int64($0.width)*Int64($0.height)<Int64($1.width)*Int64($1.height)
        }){output.maxPhotoDimensions=maxSize}
        rotation=AVCaptureDevice.RotationCoordinator(device:device,previewLayer:nil)
        bayerSupportedByLens[device.uniqueID]=bayerFormat != nil
        if preferredSource == .appleProRAW && output.isAppleProRAWSupported {output.isAppleProRAWEnabled=true}
        if wanted{session.startRunning()}
        if preferredSource == .appleProRAW && proRAWFormat==nil{
            publishReady("此镜头未提供 ProRAW；已显示可用格式，请确认")
        }else{publishReady()}
    }
    func selectLens(_ id:String){
        queue.async{[weak self] in
            guard let self,self.wanted,self.pendingID==nil,id != self.input?.device.uniqueID,
                  let device=self.devices.first(where:{$0.uniqueID==id}) else{return}
            DispatchQueue.main.async{self.ready=false;self.status="正在切换物理镜头"}
            self.configure(device)
        }
    }
    func selectSource(_ source:CameraSource){
        queue.async{[weak self] in
            guard let self,self.wanted,self.input != nil,self.pendingID==nil else{return}
            if source == .appleProRAW && !self.output.isAppleProRAWSupported{
                self.publishReady("当前设备/镜头未提供 Apple ProRAW");return
            }
            // Apple documents setting this before startRunning; never switch
            // format during an in-flight shutter or pretend unsupported RAW.
            let wantsPro=source == .appleProRAW
            if self.output.isAppleProRAWEnabled != wantsPro{
                DispatchQueue.main.async{self.ready=false;self.status="正在配置原始照片管线"}
                if self.session.isRunning{self.session.stopRunning()}
                self.session.beginConfiguration()
                self.output.isAppleProRAWEnabled=wantsPro
                self.session.commitConfiguration()
                if self.wanted{self.session.startRunning()}
            }
            self.preferredSource=source
            if wantsPro && self.proRAWFormat==nil{
                self.publishReady("设备未公布 ProRAW 像素格式；请确认当前可用格式")
            }else if source == .bayerRAW && self.bayerFormat==nil{
                self.publishReady("当前镜头未公布 Bayer RAW；请确认 JPEG")
            }else{self.publishReady()}
        }
    }
    func focus(at point:CGPoint){
        queue.async{[weak self] in
            guard let self,self.wanted,let device=self.input?.device,
                  self.pendingID==nil else{return}
            do{
                try device.lockForConfiguration();defer{device.unlockForConfiguration()}
                if device.isFocusPointOfInterestSupported,device.isFocusModeSupported(.autoFocus){
                    device.focusPointOfInterest=point;device.focusMode = .autoFocus
                }
                if device.isExposurePointOfInterestSupported,device.isExposureModeSupported(.autoExpose){
                    device.exposurePointOfInterest=point;device.exposureMode = .autoExpose
                }
            }catch{self.publishReady("无法设置对焦 / 测光点")}
        }
    }
    func stop(){
        queue.async{[weak self] in
            guard let self else{return}
            self.wanted=false
            if self.session.isRunning{self.session.stopRunning()}
        }
    }
    func capture(){
        queue.async{[weak self] in
            guard let self,self.wanted,self.session.isRunning,self.pendingID==nil else{return}
            let settings:AVCapturePhotoSettings
            let source:CameraSource
            if self.activeCaptureSource.isRaw{
                let requested=self.activeCaptureSource
                let raw:OSType?=requested == .appleProRAW ? self.proRAWFormat:self.bayerFormat
                guard let raw else{
                    // No invisible downgrade inside a shutter.
                    self.preferredSource = .jpeg
                    self.publishReady("所选 RAW 格式已失效，请确认当前格式后重拍");return
                }
                settings=AVCapturePhotoSettings(rawPixelFormatType:raw);source=requested
            }else{
                guard self.output.availablePhotoCodecTypes.contains(.jpeg) else{
                    self.publishReady("当前镜头没有 JPEG 编码能力");return
                }
                settings=AVCapturePhotoSettings(format:[AVVideoCodecKey:AVVideoCodecType.jpeg]);source = .jpeg
                let maximum=self.output.maxPhotoDimensions
                if maximum.width>0 && maximum.height>0{
                    settings.maxPhotoDimensions=maximum
                }
                settings.photoQualityPrioritization = .quality
            }
            if let connection=self.output.connection(with:.video),
               let angle=self.rotation?.videoRotationAngleForHorizonLevelCapture,
               connection.isVideoRotationAngleSupported(angle){connection.videoRotationAngle=angle}
            self.pendingID=settings.uniqueID;self.pendingSource=source
            self.pendingFile=nil;self.pendingError=nil
            DispatchQueue.main.async{self.ready=false;self.status="正在拍摄 \(source.title)"}
            self.output.capturePhoto(with:settings,delegate:self)
        }
    }
    func photoOutput(_ output:AVCapturePhotoOutput,didFinishProcessingPhoto photo:AVCapturePhoto,error:Error?){
        let id=photo.resolvedSettings.uniqueID
        let actualRaw=photo.isRawPhoto
        let data=error==nil ? photo.fileDataRepresentation():nil
        // The delivered file has its own lifetime independent of the
        // SwiftUI camera sheet. Retain the controller through this queued
        // write; a late callback must not discard actual bytes because the
        // user navigated back or the camera is no longer wanted.
        queue.async{[self] in
            guard self.pendingID==id,let source=self.pendingSource,self.pendingFile==nil else{return}
            guard let data else{
                self.pendingError=error?.localizedDescription ?? "相机没有返回可保全的原片";return
            }
            do{
                self.pendingFile=try CameraOriginalStore.archive(data,requested:source,providerRaw:actualRaw)
            }catch{self.pendingError=error.localizedDescription+" 已写入的原始文件仍可从原片档案恢复。"}
        }
    }
    func photoOutput(_ output:AVCapturePhotoOutput,didFinishCaptureFor resolvedSettings:AVCaptureResolvedPhotoSettings,error:Error?){
        let id=resolvedSettings.uniqueID
        queue.async{[self] in
            guard self.pendingID==id else{return}
            let file=self.pendingFile
            let failure=self.pendingError ?? error?.localizedDescription
            self.pendingID=nil;self.pendingSource=nil;self.pendingFile=nil;self.pendingError=nil
            guard self.wanted else{return} // originals still retained if dismissed mid-shutter
            if !self.session.isRunning && self.input != nil{self.session.startRunning()}
            if let file{
                guard file.canOpen else{
                    self.publishReady("设备返回未识别的容器；原始字节已保存在原片档案，不会伪装成 RAW。")
                    return
                }
                self.publishReady(file.receipt?.note ?? "原片已保全 · 正在打开暗房")
                DispatchQueue.main.async{[weak self] in self?.onPhoto?(file)}
            }else{
                self.publishReady(failure ?? "未得到原片")
            }
        }
    }
}

private final class CameraPreviewUIView:UIView{
    override class var layerClass:AnyClass{AVCaptureVideoPreviewLayer.self}
    var preview:AVCaptureVideoPreviewLayer{layer as! AVCaptureVideoPreviewLayer}
    var focus:((CGPoint)->Void)?
    private var deviceID:String?
    private var rotation:AVCaptureDevice.RotationCoordinator?
    private var observation:NSKeyValueObservation?
    private let reticle=CAShapeLayer()
    private var reticleGeneration=0
    func setup(){
        preview.videoGravity = .resizeAspectFill
        layer.addSublayer(reticle);reticle.fillColor=UIColor.clear.cgColor
        reticle.strokeColor=UIColor.systemYellow.cgColor;reticle.lineWidth=1.5;reticle.opacity=0
        addGestureRecognizer(UITapGestureRecognizer(target:self,action:#selector(tap(_:))))
    }
    func useDevice(_ device:AVCaptureDevice?){
        guard deviceID != device?.uniqueID else{return}
        observation=nil;rotation=nil;deviceID=device?.uniqueID
        guard let device else{return}
        let coordinator=AVCaptureDevice.RotationCoordinator(device:device,previewLayer:preview)
        rotation=coordinator
        observation=coordinator.observe(\.videoRotationAngleForHorizonLevelPreview,options:[.initial,.new]){[weak self] _,_ in
            DispatchQueue.main.async{self?.applyRotation()}
        }
    }
    override func layoutSubviews(){super.layoutSubviews();applyRotation()}
    private func applyRotation(){
        guard let angle=rotation?.videoRotationAngleForHorizonLevelPreview,
              let c=preview.connection,c.isVideoRotationAngleSupported(angle) else{return}
        c.videoRotationAngle=angle
    }
    @objc private func tap(_ recognizer:UITapGestureRecognizer){
        let point=recognizer.location(in:self)
        focus?(preview.captureDevicePointConverted(fromLayerPoint:point))
        reticle.removeAllAnimations()
        reticleGeneration+=1
        let generation=reticleGeneration
        CATransaction.begin();CATransaction.setDisableActions(true)
        reticle.frame=bounds
        reticle.path=UIBezierPath(roundedRect:CGRect(x:point.x-28,y:point.y-28,width:56,height:56),cornerRadius:6).cgPath
        reticle.opacity=0
        CATransaction.commit()
        if UIAccessibility.isReduceMotionEnabled{
            CATransaction.begin();CATransaction.setDisableActions(true);reticle.opacity=1;CATransaction.commit()
            DispatchQueue.main.asyncAfter(deadline:.now()+0.8){[weak self] in
                guard let self,self.reticleGeneration==generation else{return}
                CATransaction.begin();CATransaction.setDisableActions(true);self.reticle.opacity=0;CATransaction.commit()
            }
        }else{
            let fade=CABasicAnimation(keyPath:"opacity");fade.fromValue=1;fade.toValue=0;fade.duration=0.85
            reticle.add(fade,forKey:"focus-fade")
        }
    }
}
private struct NativeFinder:UIViewRepresentable{
    let session:AVCaptureSession
    let device:AVCaptureDevice?
    let focus:(CGPoint)->Void
    func makeUIView(context:Context)->CameraPreviewUIView{
        let view=CameraPreviewUIView();view.setup()
        view.preview.session=session;view.focus=focus;view.useDevice(device);return view
    }
    func updateUIView(_ view:CameraPreviewUIView,context:Context){view.focus=focus;view.useDevice(device)}
}

struct NativeCamera:View{
    @StateObject private var controller=CameraController()
    @Environment(\.dismiss) private var dismiss
    @Environment(\.scenePhase) private var scenePhase
    let onCapture:(CameraArchiveEntry)->Void
    var body:some View{
        ZStack{
            Color.black.ignoresSafeArea()
            NativeFinder(session:controller.session,device:controller.previewDevice,focus:controller.focus(at:)).ignoresSafeArea()
            VStack(spacing:12){
                HStack{
                    Button{dismiss()}label:{Image(systemName:"xmark").frame(width:44,height:44)}
                        .background(.ultraThinMaterial,in:Circle()).accessibilityLabel("关闭相机")
                    Spacer()
                    VStack(alignment:.trailing,spacing:3){
                        Text(controller.status).font(.caption.monospaced())
                        if controller.source == .jpeg,let mp=controller.jpegMegapixels{
                            Text("此镜头 JPEG 上限 \(mp) MP").font(.caption2).foregroundStyle(.secondary)
                        }else if controller.source.isRaw{
                            Text(controller.source == .appleProRAW ? "实际 ProRAW 像素与计算处理由设备提供":"实际 Bayer RAW 像素由设备提供").font(.caption2).foregroundStyle(.secondary)
                        }
                    }.padding(10).background(.ultraThinMaterial,in:RoundedRectangle(cornerRadius:14))
                }
                Spacer()
                if !controller.lenses.isEmpty{
                    ScrollView(.horizontal,showsIndicators:false){
                        HStack(spacing:8){
                            ForEach(controller.lenses){lens in
                                Button{controller.selectLens(lens.id)}label:{
                                    Text(lens.title).font(.subheadline.weight(.medium)).padding(.horizontal,12).frame(minHeight:44)
                                        .background(controller.activeLens==lens.id ? Color.white.opacity(0.19):.clear,in:Capsule())
                                }.buttonStyle(.plain).accessibilityAddTraits(controller.activeLens==lens.id ? .isSelected:[])
                            }
                        }.padding(4).background(.ultraThinMaterial,in:Capsule())
                    }.fixedSize(horizontal:false,vertical:true).disabled(!controller.ready)
                }
                HStack(spacing:24){
                    HStack(spacing:4){
                        ForEach(CameraSource.allCases){source in
                            Button{controller.selectSource(source)}label:{
                                Text(source.title).font(.caption.monospaced().weight(.medium)).padding(10)
                                    .background(controller.source==source ? .white.opacity(0.18):.clear,in:Capsule())
                            }.buttonStyle(.plain).disabled(!controller.ready || (source == .bayerRAW && !controller.rawAvailable) || (source == .appleProRAW && !controller.proRAWAvailable))
                                .accessibilityAddTraits(controller.source==source ? .isSelected:[])
                        }
                    }.padding(3).background(.ultraThinMaterial,in:Capsule())
                    Button{controller.capture()}label:{
                        ZStack{
                            Circle().stroke(.white,lineWidth:2).frame(width:76,height:76)
                            Circle().fill(.white).frame(width:64,height:64)
                        }
                    }.disabled(!controller.ready).accessibilityLabel("拍摄照片")
                }
                Text("原片已独立保存在“文件”中的 Argentroom Originals，可在暗房工程再次打开；显影不覆盖原片。")
                    .font(.caption2).multilineTextAlignment(.center).padding(8)
                    .background(.ultraThinMaterial,in:RoundedRectangle(cornerRadius:12))
            }.padding().foregroundStyle(.white)
        }
        .onAppear{
            controller.onPhoto={entry in onCapture(entry);dismiss()}
            controller.start()
        }
        .onChange(of:scenePhase){_,phase in
            if phase == .background{controller.stop()}
            else if phase == .active{controller.start()}
        }
        .onDisappear{controller.onPhoto=nil;controller.stop()}
    }
}
