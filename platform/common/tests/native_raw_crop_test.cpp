// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
struct FD{int v;~FD(){if(v>=0)close(v);}};
int main(int argc,char**argv){
    if(argc!=3)return 2;
    auto* ctx=ar_create(argv[1]);if(!ctx)return 2;
    AROptions recipe{};ar_default_options(&recipe);recipe.crop_active=1;
    recipe.crop_center_x=.5f;recipe.crop_center_y=.5f;recipe.crop_size_x=.294f;recipe.crop_size_y=.22f;
    recipe.grain=0;
    bool ok=true;size_t small=0;
    for(int mode=0;mode<3;mode++){
        FD source{open(argv[2],O_RDONLY)};char tmp[]="/tmp/ar-geom-XXXXXX";FD scratch{mkstemp(tmp)};
        if(source.v<0||scratch.v<0)return 3;unlink(tmp);
        ARRawOptions raw{};ar_default_raw_options(&raw);
        raw.preview=mode!=2;raw.pixel_ceiling=mode==2?3'000'000:500'000;raw.edge_ceiling=mode==2?9000:1400;
        raw.admitted_bytes=1400ull*1024*1024;
        if(mode){raw.crop_active=1;raw.crop_size_x=recipe.crop_size_x;raw.crop_size_y=recipe.crop_size_y;}
        ARRawInfo info{};ARLinearRaw* decoded=nullptr;ARImage developed{};
        auto time=std::chrono::steady_clock::now();
        int rc=ar_decode_raw_fd(source.v,scratch.v,&raw,nullptr,&info,&decoded);
        if(!rc)rc=ar_render_linear_raw(ctx,decoded,&recipe,nullptr,&developed);
        auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-time).count();
        const size_t pixels=size_t(developed.width)*developed.height;
        const bool valid=rc==0 && developed.rgba && info.processed_bits==16&&pixels>0&&pixels<=size_t(raw.pixel_ceiling);
        const bool more=mode!=1||pixels>small*2;
        if(!mode)small=pixels;
        std::printf("mode=%d real decoded geometry=%dx%d half=%d 16bit=%d actual crop=%dx%d pixels=%zu requested ceiling=%d time=%.1fms %s\n",
            mode,info.width,info.height,info.half_size_requested,info.processed_bits,developed.width,developed.height,pixels,raw.pixel_ceiling,ms,
            valid&&more?"PASS":ar_last_error());
        ARImage fullRef{},cropRef{};
        bool comparable=decoded&&ar_linear_raw_reference(decoded,nullptr,&fullRef)==0&&
            ar_linear_raw_reference_crop(decoded,&recipe,nullptr,&cropRef)==0;
        int x,y,cw,ch;
        comparable=comparable&&ar_crop_rect(fullRef.width,fullRef.height,recipe.crop_center_x,recipe.crop_center_y,
            recipe.crop_size_x,recipe.crop_size_y,&x,&y,&cw,&ch)==0&&cw==cropRef.width&&ch==cropRef.height;
        if(comparable)for(int row=0;row<ch;row++)comparable=comparable&&
            std::memcmp(cropRef.rgba+size_t(row)*cw*4,fullRef.rgba+(size_t(row+y)*fullRef.width+x)*4,size_t(cw)*4)==0;
        std::printf("reference actual cropped-only RGBA agrees exactly with full-reference crop=%d bytes %zu -> %zu\n",
            comparable,fullRef.byte_count,cropRef.byte_count);
        ok=ok&&valid&&more&&comparable;
        ar_image_free(&fullRef);ar_image_free(&cropRef);ar_image_free(&developed);ar_linear_raw_destroy(decoded);
    }
    ar_destroy(ctx);return ok?0:1;
}
