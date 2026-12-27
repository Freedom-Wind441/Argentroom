// A true UIKit zoomable photographic surface; no bitmap re-render while panning.
import SwiftUI
import UIKit

struct PhotoViewport: UIViewRepresentable {
    let image: UIImage
    let identity: UUID
    let accessibilityTitle: String
    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeUIView(context: Context) -> UIScrollView {
        let scroll=CanvasScrollView()
        scroll.backgroundColor = .black
        scroll.minimumZoomScale=1;scroll.maximumZoomScale=8
        scroll.bouncesZoom=true;scroll.showsVerticalScrollIndicator=false
        scroll.showsHorizontalScrollIndicator=false
        scroll.contentInsetAdjustmentBehavior = .never
        scroll.delegate=context.coordinator
        let view=context.coordinator.photo
        view.contentMode = .scaleAspectFit
        view.isAccessibilityElement=true;view.accessibilityTraits = .image
        scroll.addSubview(view)
        context.coordinator.scroll=scroll
        scroll.boundsDidChange={ [weak coordinator=context.coordinator] in coordinator?.layout(reset:false) }
        let tap=UITapGestureRecognizer(target:context.coordinator,action:#selector(Coordinator.zoomTap(_:)))
        tap.numberOfTapsRequired=2
        scroll.addGestureRecognizer(tap)
        return scroll
    }
    func updateUIView(_ uiView:UIScrollView,context:Context) {
        let c=context.coordinator
        let samePhoto=c.identity==identity
        let changedSize=c.photo.image?.size != image.size
        c.photo.image=image;c.photo.accessibilityLabel=accessibilityTitle
        if !samePhoto || changedSize || c.photo.bounds.isEmpty {
            c.identity=identity;c.layout(reset:!samePhoto)
        }
    }
    private final class CanvasScrollView: UIScrollView {
        var boundsDidChange:(()->Void)?
        private var previous=CGSize.zero
        override func layoutSubviews(){
            super.layoutSubviews()
            if bounds.size != previous{
                previous=bounds.size;boundsDidChange?()
            }
        }
    }
    final class Coordinator: NSObject,UIScrollViewDelegate {
        weak var scroll:UIScrollView?
        let photo=UIImageView()
        var identity:UUID?
        private var changing=false
        func layout(reset:Bool){
            guard !changing,let s=scroll,let image=photo.image,s.bounds.width>0,s.bounds.height>0 else{return}
            changing=true;defer{changing=false}
            let oldZoom=reset ? 1:s.zoomScale
            let oldSize=s.contentSize
            let center=CGPoint(x:s.contentOffset.x+s.bounds.width/2,y:s.contentOffset.y+s.bounds.height/2)
            let normalized=CGPoint(x:oldSize.width>0 ? center.x/oldSize.width:0.5,
                                   y:oldSize.height>0 ? center.y/oldSize.height:0.5)
            s.setZoomScale(1,animated:false)
            let factor=min(s.bounds.width/max(1,image.size.width),s.bounds.height/max(1,image.size.height))
            let size=CGSize(width:image.size.width*factor,height:image.size.height*factor)
            photo.frame=CGRect(origin:.zero,size:size);s.contentSize=size
            s.contentInset=centeredInsets(s)
            if oldZoom>1 {
                s.setZoomScale(oldZoom,animated:false);s.contentInset=centeredInsets(s)
                let minX = -s.contentInset.left,minY = -s.contentInset.top
                let maxX=max(minX,s.contentSize.width-s.bounds.width+s.contentInset.right)
                let maxY=max(minY,s.contentSize.height-s.bounds.height+s.contentInset.bottom)
                s.contentOffset=CGPoint(x:min(maxX,max(minX,normalized.x*s.contentSize.width-s.bounds.width/2)),
                                        y:min(maxY,max(minY,normalized.y*s.contentSize.height-s.bounds.height/2)))
            }else{s.contentOffset=CGPoint(x:-s.contentInset.left,y:-s.contentInset.top)}
        }
        private func centeredInsets(_ s:UIScrollView)->UIEdgeInsets{
            let x=max(0,(s.bounds.width-s.contentSize.width)/2)
            let y=max(0,(s.bounds.height-s.contentSize.height)/2)
            return UIEdgeInsets(top:y,left:x,bottom:y,right:x)
        }
        func viewForZooming(in scrollView:UIScrollView)->UIView?{photo}
        func scrollViewDidZoom(_ scrollView:UIScrollView){
            if !changing{scrollView.contentInset=centeredInsets(scrollView)}
        }
        @objc func zoomTap(_ recognizer:UITapGestureRecognizer){
            guard let s=scroll else{return}
            let animated = !UIAccessibility.isReduceMotionEnabled
            if s.zoomScale>1.01 {s.setZoomScale(1,animated:animated);return}
            let point=recognizer.location(in:photo);let scale=min(2,s.maximumZoomScale)
            s.zoom(to:CGRect(x:point.x-s.bounds.width/(scale*2),y:point.y-s.bounds.height/(scale*2),
                             width:s.bounds.width/scale,height:s.bounds.height/scale),animated:animated)
        }
    }
}

struct DarkroomPressStyle:ButtonStyle{
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    func makeBody(configuration:Configuration)->some View{
        configuration.label
            .scaleEffect(configuration.isPressed && !reduceMotion ? 0.975:1)
            .opacity(configuration.isPressed ? 0.86:1)
            .animation(reduceMotion ? nil:.spring(response:0.24,dampingFraction:0.83),value:configuration.isPressed)
    }
}
