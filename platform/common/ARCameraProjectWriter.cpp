// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARCameraProjectWriter.hpp"
#include "ARCameraProject.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

namespace ar::portable {
namespace {
using Bytes = std::array<unsigned char,32>;
constexpr size_t headerLimit = (4u << 20) + 32768;
constexpr char magic[] = "ARGPROJ\1";
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void poll(const Policy& p) { check(!p.cancelled || !p.cancelled(), "cancelled"); }
struct Hash {
#ifdef __APPLE__
    CC_SHA256_CTX ctx;
    Hash() { check(CC_SHA256_Init(&ctx), "SHA init"); }
    void add(const void* v, size_t n) { check(CC_SHA256_Update(&ctx,v,CC_LONG(n)), "SHA update"); }
    Bytes finish() { Bytes b; check(CC_SHA256_Final(b.data(),&ctx),"SHA final"); return b; }
#else
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx{EVP_MD_CTX_new(), EVP_MD_CTX_free};
    Hash() { check(ctx && EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)==1, "SHA init"); }
    void add(const void* v, size_t n) { check(EVP_DigestUpdate(ctx.get(),v,n)==1,"SHA update"); }
    Bytes finish() {
        Bytes b;
        unsigned n=0;
        check(EVP_DigestFinal_ex(ctx.get(),b.data(),&n)==1 && n==b.size(),"SHA final");
        return b;
    }
#endif
};
std::string hex(const Bytes& bytes) {
    const char digits[]="0123456789abcdef";
    std::string s;
    for (auto b:bytes) { s+=digits[b>>4]; s+=digits[b&15]; }
    return s;
}
struct File {
    int fd;
    explicit File(int f):fd(f) { check(f>=0,"open"); }
    File(const File&)=delete;
    ~File() { if (fd>=0) close(fd); }
    void readAll(void* dst,size_t n) const {
        auto p=static_cast<unsigned char*>(dst);
        while (n) {
            auto k=read(fd,p,n);
            if (k<0 && errno==EINTR) continue;
            check(k>0,"read or truncation");
            n-=k; p+=k;
        }
    }
    void eof() const {
        char c;
        check(read(fd,&c,1)==0,"trailing bytes or read error");
    }
    void put(const void* src,size_t n) const {
        auto p=static_cast<const unsigned char*>(src);
        while (n) {
            auto k=write(fd,p,n);
            if (k<0 && errno==EINTR) continue;
            check(k>0,"write");
            n-=k; p+=k;
        }
    }
};
struct Staging {
    std::string path;
    File file;
    explicit Staging(const std::string& dst)
        :path(dst+".part-XXXXXX"),file(mkstemp(path.data())) {}
    ~Staging() { unlink(path.c_str()); }
};
std::string prefix(size_t n) {
    check(n>0 && n<=headerLimit,"manifest size");
    std::string bytes(magic,8);
    for (int i=24;i>=0;i-=8) bytes+=char((n>>i)&255);
    return bytes;
}
std::string readHeader(const File& f) {
    unsigned char h[12];
    f.readAll(h,sizeof h);
    check(!memcmp(h,magic,8),"format");
    uint32_t n=0;
    for (int i=8;i<12;++i) n=(n<<8)|h[i];
    check(n>0 && n<=headerLimit,"manifest size");
    std::string s(n,'\0');
    f.readAll(s.data(),n);
    return s;
}
ARCameraProjectInfo inspect(const std::string& s) {
    ARCameraProjectInfo info{};
    check(!ar_camera_project_manifest(reinterpret_cast<const uint8_t*>(s.data()),s.size(),&info),
          "invalid manifest");
    check(info.recipe_state==2,"requires an edited Android recipe");
    return info;
}
struct Body {
    Hash body,whole;
    void add(const void* data,size_t size) { body.add(data,size); whole.add(data,size); }
    void start(const std::string& json) {
        auto h=prefix(json.size());
        add(h.data(),h.size()); add(json.data(),json.size());
    }
    Bytes finish() {
        auto footer=body.finish();
        whole.add(footer.data(),footer.size());
        return footer;
    }
};
}

Receipt derive(const Input& in,const Changes& changes,const std::string& dst,const Policy& policy) {
    poll(policy);
    check(dst.size()>11 && dst.compare(dst.size()-11,11,".argentroom")==0 &&
          dst.find('\0')==std::string::npos && in.file.find('\0')==std::string::npos,"path");
    File src(open(in.file.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
    struct stat st{};
    check(fstat(src.fd,&st)==0 && S_ISREG(st.st_mode),"source file");
    if (in.verifiedManifest) {
        const auto& m=*in.verifiedManifest;
        check(!m.empty() && m.size()<=headerLimit,"manifest size");
        Hash saved;
        saved.add(m.data(),m.size());
        check(hex(saved.finish())==in.expectedSHA256,"wrong manifest");
    }
    std::string original=in.verifiedManifest?*in.verifiedManifest:readHeader(src);
    auto info=inspect(original);
    check(uint64_t(st.st_size)==info.source_bytes+(in.verifiedManifest?0:original.size()+44),"size");
    auto edited=editManifest(original,changes);
    const uint64_t size=edited.size()+44+info.source_bytes;
    Staging stage(dst);
    const auto& out=stage.file;
    struct statvfs fs{};
    check(fstatvfs(out.fd,&fs)==0 && fs.f_frsize,"free space");
    const uint64_t available=uint64_t(fs.f_bavail)*fs.f_frsize;
    check(available>=size && available-size>=policy.reserveBytes,"insufficient space");
    Body parent,child;
    parent.start(original); child.start(edited);
    auto h=prefix(edited.size());
    out.put(h.data(),h.size()); out.put(edited.data(),edited.size());
    std::array<unsigned char,65536> buf;
    Hash payload;
    for (uint64_t left=info.source_bytes;left;) {
        poll(policy);
        size_t n=std::min<uint64_t>(left,buf.size());
        src.readAll(buf.data(),n);
        if (left==info.source_bytes) {
            bool raw=n>=4 && (!memcmp(buf.data(),"II*\0",4) || !memcmp(buf.data(),"MM\0*",4));
            bool jpeg=n>=3 && !memcmp(buf.data(),"\xff\xd8\xff",3);
            check(info.is_raw?raw:jpeg,"signature");
        }
        payload.add(buf.data(),n);
        parent.add(buf.data(),n); child.add(buf.data(),n);
        out.put(buf.data(),n); left-=n;
    }
    check(hex(payload.finish())==info.source_sha256,"source SHA");
    auto prev=parent.finish();
    if (!in.verifiedManifest) {
        Bytes trailer;
        src.readAll(trailer.data(),trailer.size());
        check(prev==trailer,"trailer");
    }
    src.eof();
    auto parentSHA=hex(parent.whole.finish());
    if (!in.verifiedManifest) check(parentSHA==in.expectedSHA256,"wrong parent");
    auto footer=child.finish();
    out.put(footer.data(),footer.size());
    check(fsync(out.fd)==0 && lseek(out.fd,0,SEEK_SET)==0,"flush");
    Hash disk;
    for (uint64_t left=size;left;) {
        poll(policy);
        size_t n=std::min<uint64_t>(left,buf.size());
        out.readAll(buf.data(),n); disk.add(buf.data(),n); left-=n;
    }
    out.eof();
    auto full=child.whole.finish();
    check(disk.finish()==full,"readback");
    Receipt result{std::move(original),std::move(parentSHA),info.source_sha256,
                   hex(full),hex(footer),info.source_bytes,size};
    poll(policy);
    check(link(stage.path.c_str(),dst.c_str())==0,"no-replace publish");
    return result;
}
}
