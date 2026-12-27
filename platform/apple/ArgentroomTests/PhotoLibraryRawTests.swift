import XCTest
@testable import Argentroom

final class PhotoLibraryRawTests:XCTestCase{
    func testRawPlusJPEGChoosesActualOriginal(){
        let jpeg=PhotoLibraryRaw.Resource(kind:.photo,uti:"public.jpeg",filename:"DSC0001.JPG")
        let raw=PhotoLibraryRaw.Resource(kind:.alternatePhoto,uti:"com.sony.arw-raw-image",filename:"DSC0001.ARW")
        let generated=PhotoLibraryRaw.Resource(kind:.other,uti:"com.adobe.raw-image",filename:"edited.dng")
        XCTAssertEqual(PhotoLibraryRaw.select([jpeg,generated,raw]),2)
        XCTAssertEqual(PhotoLibraryRaw.select([raw,jpeg]),0)
        XCTAssertNil(PhotoLibraryRaw.select([jpeg,generated]))
    }
    func testPrimaryRawPreferredAndUnknownMimeUsesKnownExtension(){
        let primary=PhotoLibraryRaw.Resource(kind:.photo,uti:"public.data",filename:"photo.CR3")
        let alternate=PhotoLibraryRaw.Resource(kind:.alternatePhoto,uti:"public.data",filename:"photo.ARW")
        XCTAssertEqual(PhotoLibraryRaw.select([alternate,primary]),1)
    }
}
