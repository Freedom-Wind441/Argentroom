// Research-only qualification of the actual checksum-pinned CC0 iPhone 12 Pro
// fixture. Never ships the specimen. GPL-3.0-or-later.
#include "raw_decoder.h"
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <stdexcept>
#include <unistd.h>
#include <atomic>
#if defined(SFRAW_TESTING)
namespace sfraw::test {
void setLibRawOpenAttemptObserverForTest(void(*)(void*),void*) noexcept;
}
#endif

using Bytes=std::vector<std::uint8_t>;
struct Tiff {
    Bytes& b; bool be;
    explicit Tiff(Bytes& bytes):b(bytes),be(bytes.at(0)=='M'){}
    uint16_t u16(size_t i)const{
        return be?uint16_t(b.at(i)<<8|b.at(i+1)):uint16_t(b.at(i)|b.at(i+1)<<8);
    }
    uint32_t u32(size_t i)const{
        uint32_t v=0; for(int k=0;k<4;++k)v|=uint32_t(b.at(i+k))<<(8*(be?3-k:k)); return v;
    }
    void p16(size_t i,uint16_t v){for(int k=0;k<2;++k)b.at(i+k)=uint8_t(v>>(8*(be?1-k:k)));}
    void p32(size_t i,uint32_t v){for(int k=0;k<4;++k)b.at(i+k)=uint8_t(v>>(8*(be?3-k:k)));}
    size_t entry(size_t ifd,uint16_t tag)const{
        for(size_t j=0;j<u16(ifd);++j){
            size_t p=ifd+2+j*12; if(u16(p)==tag)return p;
        }
        throw std::runtime_error("expected fixture tag missing");
    }
    size_t payload(size_t entry,size_t elem)const{
        return uint64_t(u32(entry+4))*elem<=4U?entry+8:u32(entry+8);
    }
    size_t raw()const{
        const size_t root=u32(4),s=entry(root,330),p=payload(s,4);
        for(size_t i=0;i<u32(s+4);++i){
            const auto ifd=u32(p+i*4);
            if(u16(entry(ifd,262)+8)==34892)return ifd;
        }
        throw std::runtime_error("expected LinearRaw SubIFD missing");
    }
};
std::uint64_t digest(const uint8_t* p,size_t bytes){
    std::uint64_t h=14695981039346656037ULL;
    for(size_t j=0;j<bytes;++j)h=(h^p[j])*1099511628211ULL;
    return h;
}
std::uint64_t pixelDigest(const argentroom::DecodeResult& r){
    return digest(reinterpret_cast<const uint8_t*>(r.rgb.data()),r.rgb.size()*sizeof(float));
}
#if defined(SFRAW_TESTING)
struct ObserveOpenAttempts{
    std::atomic<unsigned> count{0};
    ObserveOpenAttempts(){sfraw::test::setLibRawOpenAttemptObserverForTest(+[](void* p){
        static_cast<std::atomic<unsigned>*>(p)->fetch_add(1);
    },&count);}
    ~ObserveOpenAttempts(){sfraw::test::setLibRawOpenAttemptObserverForTest(nullptr,nullptr);}
};
#endif
bool qualified(const argentroom::DecodeResult& r){
    const auto& d=r.descriptor;
    return r.ok && d.version==argentroom::RawPrecisionDescriptor::kCompandedVersion &&
        d.packing==argentroom::RawPacking::LinearizedLossless &&
        d.declaredBitsPerSample==12 && d.effectiveBitsPerSample==11 &&
        d.processedBitsPerSample==16 && d.linearizedMaximum==65535 &&
        d.linearizationDistinctValues==1455 && d.whiteLevels[0]==65535 &&
        d.whiteLevels[1]==65535 && d.whiteLevels[2]==65535 && r.width>0 &&
        r.height>0 && r.rgb.size()==uint64_t(r.width)*r.height*3;
}
int main(int argc,char** argv){
    if(argc!=2){std::cerr<<"Usage: companded_dng_contract verified-iphone12pro.dng\n";return 2;}
    std::ifstream input(argv[1],std::ios::binary);
    Bytes original((std::istreambuf_iterator<char>(input)),{});
    if(original.size()<1024)return 2;
    const auto originalDigest=digest(original.data(),original.size());
    Tiff fixture(original);const size_t ifd=fixture.raw(),table=fixture.entry(ifd,50712);
    const size_t data=fixture.payload(table,2),white=fixture.entry(ifd,50717),
      black=fixture.entry(ifd,50714),bits=fixture.entry(ifd,258),
      plan=fixture.entry(ifd,284),compression=fixture.entry(ifd,259);
    int failures=0;
    auto check=[&](bool pass,const char* name){
        std::cout<<(pass?"PASS ":"FAIL ")<<name<<std::endl;if(!pass)++failures;
    };
    argentroom::DecodeOptions options;options.admittedBytes=1400ULL*1024*1024;
    options.halfSize=true;options.maxLongEdge=1700;
    auto baseline=argentroom::decodeFromBuffer(original.data(),original.size(),options);
    check(qualified(baseline),"real companded source publishes v2 receipt");
    const auto expected=pixelDigest(baseline);
    baseline.rgb.reset();
    FILE* source=std::tmpfile();
    if(source==nullptr||std::fwrite(original.data(),1,original.size(),source)!=original.size()||
       std::fflush(source)!=0||std::fseek(source,0,SEEK_SET)!=0)return 2;
    {
        auto decoded=argentroom::decodeFromFd(fileno(source),options);
        check(qualified(decoded)&&pixelDigest(decoded)==expected,"ordinary FD proxy same actual float pixels");
    }
    std::rewind(source);
    char scratch[]="/tmp/ar-companded-XXXXXX";int fd=mkstemp(scratch);
    if(fd<0)return 2;unlink(scratch);options.inputScratchFd=fd;
    {
        auto decoded=argentroom::decodeFromFd(fileno(source),options);
        check(qualified(decoded)&&pixelDigest(decoded)==expected,"mapped FD proxy same actual float pixels");
    }
    close(fd);std::fclose(source);options.inputScratchFd=-1;
    options.halfSize=false;options.maxLongEdge=0;
    {
        auto full=argentroom::decodeFromBuffer(original.data(),original.size(),options);
        check(qualified(full)&&full.width==3024&&full.height==4032,"full oriented image, never preview JPEG");
    }
    auto rejected=[&](const char* name,auto edit){
        Bytes altered=original;Tiff t(altered);edit(t);
#if defined(SFRAW_TESTING)
        ObserveOpenAttempts observed;
#endif
        auto decoded=argentroom::decodeFromBuffer(altered.data(),altered.size(),options);
        bool pass=!decoded.ok&&decoded.status==argentroom::SFRAW_ERR_PRECISION_METADATA&&
             decoded.librawCode==0&&decoded.rgb.size()==0;
#if defined(SFRAW_TESTING)
        pass=pass&&observed.count.load()==0U;
#endif
        check(pass,name);
    };
    rejected("wrong table type", [&](Tiff&t){t.p16(table+2,4);});
    rejected("overlong table", [&](Tiff&t){t.p32(table+4,65537);});
    rejected("truncated table offset", [&](Tiff&t){t.p32(table+8,0xffffffff);});
    rejected("count not matching stored bits", [&](Tiff&t){t.p32(table+4,4095);});
    rejected("non-monotone table", [&](Tiff&t){t.p16(data+4,1);});
    rejected("nonzero table origin", [&](Tiff&t){t.p16(data,1);});
    rejected("wrong white for linearized domain", [&](Tiff&t){t.p16(t.payload(white,2),4095);});
    rejected("nonzero black unqualified", [&](Tiff&t){t.p16(t.payload(black,2),1);});
    rejected("missing table with white above stored bits", [&](Tiff&t){t.p16(table,0xc6ff);});
    rejected("duplicate table aliases", [&](Tiff&t){t.p16(plan,50712);});
    rejected("TIFF alias not an admitted DNG LinearizationTable", [&](Tiff&t){t.p16(table,291);});
    rejected("mismatched stored code width", [&](Tiff&t){for(int i=0;i<3;++i)t.p16(t.payload(bits,2)+i*2,16);});
    rejected("unsupported compression cannot borrow companded qualification", [&](Tiff&t){t.p16(compression+8,52546);});
    rejected("malformed dependency table in reduced preview", [&](Tiff&t){t.p16(t.entry(t.u32(4),274),50712);});
    check(digest(original.data(),original.size())==originalDigest,"original in-memory bytes unchanged");
    std::ifstream reopened(argv[1],std::ios::binary);
    Bytes preserved((std::istreambuf_iterator<char>(reopened)),{});
    check(preserved.size()==original.size() && digest(preserved.data(),preserved.size())==originalDigest,
          "original file unchanged");
    return failures?1:0;
}
