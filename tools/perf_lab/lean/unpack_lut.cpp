// SPDX-License-Identifier: GPL-3.0-only
// Host-only prototype. Fixed shape and pin; no Android linkage or generic container parser.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <zlib.h>
#include "io/npy_lut.h"

namespace {
constexpr size_t kN = 192u*192u*81u, kHeader=128u, kBytes=kHeader+kN*2u, kPrefix=56u;
constexpr unsigned char kMagic[] = {'S','P','K','L','U','T','1',0};
constexpr unsigned char kPin[] = {
  0x52,0xf9,0x0c,0x72,0x48,0x11,0xf5,0xfa,0xb8,0x07,0x69,0xf8,0x54,0x8b,0xf2,0x4d,
  0x08,0xa5,0x21,0xeb,0x09,0xe6,0x5a,0xb6,0xe0,0x16,0x89,0x32,0x58,0xd2,0xa7,0x83
};
constexpr uint32_t kOriginalCRC=0x96509682u;

void require(bool yes, const char* what) { if(!yes) throw std::runtime_error(what); }
uint32_t read32(const unsigned char* p) {
  return uint32_t(p[0]) | (uint32_t(p[1])<<8) | (uint32_t(p[2])<<16) | (uint32_t(p[3])<<24);
}
uint16_t get(const unsigned char* p, size_t i) {
  return uint16_t(p[2*i]) | (uint16_t(p[2*i+1])<<8);
}
void add(unsigned char* p, size_t i, size_t prev) {
  uint16_t v=uint16_t(uint32_t(get(p,i))+uint32_t(get(p,prev)));
  p[2*i]=static_cast<unsigned char>(v); p[2*i+1]=static_cast<unsigned char>(v>>8);
}
std::vector<unsigned char> readBounded(const std::string& path,size_t max) {
  std::ifstream in(path,std::ios::binary|std::ios::ate);
  require(bool(in),"cannot open"); const auto n=in.tellg();
  require(n>=0 && static_cast<uint64_t>(n)<=max,"input exceeds bound");
  std::vector<unsigned char> b(static_cast<size_t>(n));
  in.seekg(0); require(bool(in.read(reinterpret_cast<char*>(b.data()),n)),"short read");
  return b;
}

std::vector<unsigned char> decode(const std::vector<unsigned char>& packed) {
  require(packed.size()>kPrefix+kHeader && packed.size()<=4u*1024u*1024u,"bad size");
  const auto* p=packed.data();
  require(std::memcmp(p,kMagic,sizeof(kMagic))==0 && read32(p+8)==192 &&
          read32(p+12)==192 && read32(p+16)==81 && read32(p+20)==kHeader &&
          std::memcmp(p+24,kPin,sizeof(kPin))==0,"bad format / original pin");
  std::vector<unsigned char> out(kBytes);
  std::memcpy(out.data(),p+kPrefix,kHeader);
  z_stream z{};
  require(inflateInit2(&z,-MAX_WBITS)==Z_OK,"inflateInit2");
  z.next_in=const_cast<Bytef*>(p+kPrefix+kHeader);
  z.avail_in=static_cast<uInt>(packed.size()-kPrefix-kHeader);
  z.next_out=out.data()+kHeader; z.avail_out=static_cast<uInt>(kN*2);
  const auto result=inflate(&z,Z_FINISH);
  const bool exact=result==Z_STREAM_END && z.total_out==kN*2 && z.avail_in==0;
  inflateEnd(&z); require(exact,"truncated, trailing or oversized compressed stream");
  auto* words=out.data()+kHeader;
  for(size_t i=0;i<kN;i+=81)
    for(size_t j=1;j<81;++j) add(words,i+j,i+j-1);
  for(size_t y=0;y<192;++y)
    for(size_t x=1;x<192;++x)
      for(size_t j=0;j<81;++j) { size_t i=(y*192+x)*81+j; add(words,i,i-81); }
  for(size_t i=192*81;i<kN;++i) add(words,i,i-192*81);
  // SHA field is an identity pin, not self-authenticating crypto. Verify actual
  // reconstructed bytes against the fixed original CRC as an additional error check.
  // The external proof compares SHA-256 and every byte with the original. Production
  // must preserve APK signer and run generation/quality gates; do not trust arbitrary packs.
  require(crc32(0,out.data(),static_cast<uInt>(out.size()))==kOriginalCRC,"decoded CRC mismatch");
  return out;
}
template<class Rep> double median(std::vector<Rep> t) {
  std::sort(t.begin(),t.end()); return t[t.size()/2];
}
}

int main(int argc,char** argv) {
  try {
    require(argc==4,"usage: unpack_lut PACK ORIGINAL.npy OUTPUT.npy");
    auto pack=readBounded(argv[1],4u*1024u*1024u), original=readBounded(argv[2],kBytes);
    auto decoded=decode(pack);
    require(decoded==original,"decoded bytes differ");
    // Preserve the production parser and compare all decoded doubles exactly.
    auto parse=[](auto& b) {
      return spk::parse_npy(reinterpret_cast<const char*>(b.data()),b.size(),"spectral");
    };
    auto a=parse(original), b=parse(decoded);
    require(a.shape==b.shape && a.data.size()==b.data.size() &&
      std::memcmp(a.data.data(),b.data.data(),a.data.size()*sizeof(double))==0,"parsed LUT differs");
    for(const auto& offset: {size_t(0),size_t(8),size_t(24),size_t(56),pack.size()/2}) {
      auto bad=pack; bad[offset]^=0x80;
      bool rejected=false; try{decode(bad);}catch(const std::runtime_error&){rejected=true;}
      require(rejected,"corruption not rejected");
    }
    for(unsigned mode=0;mode<2;++mode) {
      auto bad=pack; if(mode==0)bad.pop_back();else bad.push_back(0);
      bool rejected=false;try{decode(bad);}catch(const std::runtime_error&){rejected=true;}
      require(rejected,"bad stream length not rejected");
    }
    using Clock=std::chrono::steady_clock;
    std::vector<double> rawTimes,packedTimes;
    for(int i=0;i<9;++i) {
      auto t=Clock::now();auto raw=parse(original);
      auto mid=Clock::now();auto again=decode(pack);auto val=parse(again);
      auto end=Clock::now();
      require(raw.data==val.data,"repeated parse differs");
      rawTimes.push_back(std::chrono::duration<double,std::milli>(mid-t).count());
      packedTimes.push_back(std::chrono::duration<double,std::milli>(end-mid).count());
    }
    std::ifstream existing(argv[3]);require(!existing,"output exists");
    std::ofstream out(argv[3],std::ios::binary);
    require(bool(out.write(reinterpret_cast<const char*>(decoded.data()),decoded.size())),"write failed");
    std::cout<<"byte equality "<<decoded.size()<<"; float64 bit equality "<<a.data.size()
             <<"; 7 corrupt/truncated fixtures rejected; in-memory parse ms median "<<median(rawTimes)
             <<"; decode+parse ms median "<<median(packedTimes)<<"\n";
    return 0;
  } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
}
