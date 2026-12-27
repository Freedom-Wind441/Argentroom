// Native document selection. Preserve camera originals, not thumbnails.
// GPL-3.0-or-later.
import SwiftUI
import UIKit
import UniformTypeIdentifiers

struct NativeOriginalPicker:UIViewControllerRepresentable {
    let onSelection:(URL)->Void
    let onCancel:()->Void
    static var acceptedTypes:[UTType]{
        // Explicit supported camera types supplement .rawImage where a
        // provider has only registered a filename extension. Do not accept
        // all public.data or directories as photographs.
        let cameraTypes=RawDocument.extensions.sorted().compactMap{
            UTType(filenameExtension:$0,conformingTo:.rawImage)
        }
        return [.image,.rawImage,UTType(exportedAs:"com.argentroom.project",conformingTo:.data)] + cameraTypes
    }
    func makeCoordinator()->Coordinator{Coordinator(selection:onSelection,cancel:onCancel)}
    func makeUIViewController(context:Context)->UIDocumentPickerViewController {
        let picker=UIDocumentPickerViewController(forOpeningContentTypes:Self.acceptedTypes,asCopy:true)
        picker.allowsMultipleSelection=false
        picker.delegate=context.coordinator
        return picker
    }
    func updateUIViewController(_ controller:UIDocumentPickerViewController,context:Context){
        context.coordinator.selection=onSelection
        context.coordinator.cancel=onCancel
    }
    final class Coordinator:NSObject,UIDocumentPickerDelegate {
        var selection:(URL)->Void
        var cancel:()->Void
        private var completed=false
        init(selection:@escaping(URL)->Void,cancel:@escaping()->Void){
            self.selection=selection;self.cancel=cancel
        }
        func documentPicker(_ controller:UIDocumentPickerViewController,didPickDocumentsAt urls:[URL]){
            guard !completed else{return};completed=true
            guard urls.count==1,let url=urls.first else{cancel();return}
            selection(url)
        }
        func documentPickerWasCancelled(_ controller:UIDocumentPickerViewController){
            guard !completed else{return};completed=true;cancel()
        }
    }
}
