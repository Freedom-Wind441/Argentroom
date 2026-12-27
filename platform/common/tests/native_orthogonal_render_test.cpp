// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include "raw_decoder.h"
#include "../OrthogonalRotation.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <fcntl.h>
#include <unistd.h>
#include <vector>
struct FD{int value;~FD(){if(value>=0)close(value);}};
struct Image{ARImage v{};~Image(){ar_image_free(&v);}};
using Raw=std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)>;
static Raw load(const char* path,ARRawOptions opts,ARRawInfo& info){
    FD source{open(path,O_RDONLY)};char tmp[]="/tmp/ar-turn-XXXXXX";FD scratch{mkstemp(tmp)};
    assert(source.value>=0&&scratch.value>=0&&unlink(tmp)==0);
    ARLinearRaw* raw=nullptr;
    int rc=ar_decode_raw_fd(source.value,scratch.value,&opts,nullptr,&info,&raw);
    if(rc)std::fprintf(stderr,"%s\n",ar_last_error());
    assert(rc==0&&info.processed_bits==16&&raw);
    return Raw(raw,ar_linear_raw_destroy);
}
static bool same(const ARImage& a,const ARImage& b){
    return a.width==b.width&&a.height==b.height&&a.byte_count==b.byte_count&&
        a.byte_count>0&&std::memcmp(a.rgba,b.rgba,a.byte_count)==0;
}
int main(int argc,char**argv){
    if(argc!=3)return 2;
    auto ctx=std::unique_ptr<ARContext,decltype(&ar_destroy)>(ar_create(argv[1]),ar_destroy);assert(ctx);
    AROptions recipe{};ar_default_options(&recipe);recipe.film_id="kodak_vision3_500t";recipe.grain=0;
    recipe.creative_temperature=13;recipe.creative_tint=-7;
    ARRawOptions opts{};ar_default_raw_options(&opts);
    opts.preview=1;opts.pixel_ceiling=350000;opts.edge_ceiling=1700;opts.admitted_bytes=1400ull*1024*1024;
    ARRawInfo info{};
    auto small=load(argv[2],opts,info);
    Image upright;assert(ar_linear_raw_reference(small.get(),nullptr,&upright.v)==0);
    const size_t sourcePixels=ar_linear_raw_pixel_count(small.get());
    for(int turn:{0,90,180,270}){
        recipe.manual_rotation=turn;recipe.crop_active=1;
        recipe.crop_center_x=.37f;recipe.crop_center_y=.62f;recipe.crop_size_x=.48f;recipe.crop_size_y=.31f;
        Image expectedRef,actualRef,borrowed,disposable;
        assert(ar_reference_rgba(upright.v.rgba,upright.v.byte_count,upright.v.width,upright.v.height,
            &recipe,nullptr,&expectedRef.v)==0);
        assert(ar_linear_raw_reference_crop(small.get(),&recipe,nullptr,&actualRef.v)==0);
        assert(same(expectedRef.v,actualRef.v));
        assert(ar_render_linear_raw(ctx.get(),small.get(),&recipe,nullptr,&borrowed.v)==0);
        auto owned=load(argv[2],opts,info);
        assert(ar_render_linear_raw_consuming(ctx.get(),owned.get(),&recipe,nullptr,&disposable.v)==0);
        assert(same(borrowed.v,disposable.v));assert(ar_linear_raw_pixel_count(owned.get())==0);
        assert(borrowed.v.width==actualRef.v.width&&borrowed.v.height==actualRef.v.height);
        assert(ar_linear_raw_pixel_count(small.get())==sourcePixels);
        std::printf("actual 16bit RAW turn=%d crop=%dx%d borrowed/consuming and pixel reference exact (%zu bytes)\n",
            turn,borrowed.v.width,borrowed.v.height,borrowed.v.byte_count);
    }
    Image preserved;assert(ar_linear_raw_reference(small.get(),nullptr,&preserved.v)==0);assert(same(upright.v,preserved.v));
    // True deep crop before a full-frame display reference would be wasteful.
    // Test its direct reference against an independently extracted rectangle
    // of the precise same high-sample RAW proxy.
    recipe.manual_rotation=90;recipe.crop_size_x=.27f;recipe.crop_size_y=.21f;
    opts.crop_active=1;opts.crop_size_x=recipe.crop_size_y;opts.crop_size_y=recipe.crop_size_x;
    opts.pixel_ceiling=500000;
    auto deep=load(argv[2],opts,info);
    const auto retained=ar_linear_raw_pixel_count(deep.get());
    Image full,expect,actual,developed;
    assert(ar_linear_raw_reference(deep.get(),nullptr,&full.v)==0);
    assert(ar_reference_rgba(full.v.rgba,full.v.byte_count,full.v.width,full.v.height,&recipe,nullptr,&expect.v)==0);
    assert(ar_linear_raw_reference_crop(deep.get(),&recipe,nullptr,&actual.v)==0&&same(expect.v,actual.v));
    assert(ar_render_linear_raw_consuming(ctx.get(),deep.get(),&recipe,nullptr,&developed.v)==0);
    assert(developed.v.width==actual.v.width&&developed.v.height==actual.v.height);
    assert(size_t(developed.v.width)*developed.v.height<=size_t(opts.pixel_ceiling));
    std::printf("actual deep RAW proxy %llu pixels -> %dx%d rotated crop, reference exact, 16bit=%d\n",
        (unsigned long long)retained,actual.v.width,actual.v.height,info.processed_bits);
    // Reuse one *dedicated* true deep RAW proxy across multiple stock
    // proofs without another full oriented copy. Creative and geometry
    // identities are checked; original comparison cannot use it.
    auto proof=load(argv[2],opts,info);
    assert(ar_prepare_linear_raw_creative(proof.get(),&recipe,nullptr)==0);
    assert(ar_prepare_linear_raw_rotation(proof.get(),recipe.manual_rotation,nullptr)==0);
    assert(ar_prepare_linear_raw_rotation(proof.get(),recipe.manual_rotation,nullptr)==0);
    assert(ar_prepare_linear_raw_rotation(proof.get(),180,nullptr)!=0);
    Image unavailable;assert(ar_linear_raw_reference(proof.get(),nullptr,&unavailable.v)!=0);
    for(const char* film:{"kodak_vision3_500t","kodak_portra_400","fujifilm_velvia_100"}){
        AROptions trial=recipe;trial.film_id=film;
        Image retainedProof,independent;
        assert(ar_render_linear_raw(ctx.get(),proof.get(),&trial,nullptr,&retainedProof.v)==0);
        auto separate=load(argv[2],opts,info);
        assert(ar_render_linear_raw_consuming(ctx.get(),separate.get(),&trial,nullptr,&independent.v)==0);
        assert(same(retainedProof.v,independent.v));
        std::printf("deep prepared proof %s %dx%d independently rotated/decoded exact (%llu pixels retained)\n",
            film,retainedProof.v.width,retainedProof.v.height,(unsigned long long)ar_linear_raw_pixel_count(proof.get()));
    }
    AROptions wrong=recipe;wrong.manual_rotation=270;
    assert(ar_render_linear_raw(ctx.get(),proof.get(),&wrong,nullptr,&unavailable.v)!=0);
    wrong=recipe;wrong.creative_tint+=1;
    assert(ar_render_linear_raw(ctx.get(),proof.get(),&wrong,nullptr,&unavailable.v)!=0);
    assert(!unavailable.v.rgba);
    // Explicit real float decode supplies an independent pre-rotated input
    // oracle for the common borrowed and exclusive linear render paths.
    FD fd{open(argv[2],O_RDONLY)};char tmp[]="/tmp/ar-turn-linear-XXXXXX";FD scratch{mkstemp(tmp)};
    assert(fd.value>=0&&scratch.value>=0&&unlink(tmp)==0);
    argentroom::DecodeOptions d;d.halfSize=true;d.maxLongEdge=1200;
    d.inputScratchFd=scratch.value;d.admittedBytes=1400ull*1024*1024;
    auto decoded=argentroom::decodeFromFd(fd.value,d);assert(decoded.ok);
    const int w=decoded.width,h=decoded.height;
    const size_t count=decoded.rgb.size(),n=count/3;
    assert(n==size_t(w)*h&&n<2'000'000);
    std::vector<float> unaltered(decoded.rgb.data(),decoded.rgb.data()+count);
    for(int turn:{90,180,270}){
        recipe.manual_rotation=turn;
        recipe.frame_format="135";recipe.frame_fog=.35f;recipe.frame_leaks=.1f;
        Image a,b,c,preparedProof;
        std::vector<float> explicitTurn(count),owned=unaltered,prepared=unaltered;
        assert((ar_turn::copy<float,3>(unaltered.data(),explicitTurn.data(),w,h,n,turn,[]{return false;})));
        AROptions explicitRecipe=recipe;explicitRecipe.manual_rotation=0;
        int nw=ar_turn::swaps_axes(turn)?h:w,nh=ar_turn::swaps_axes(turn)?w:h;
        assert(ar_render_linear_romm(ctx.get(),explicitTurn.data(),count,nw,nh,&explicitRecipe,nullptr,&a.v)==0);
        assert(ar_render_linear_romm(ctx.get(),unaltered.data(),count,w,h,&recipe,nullptr,&b.v)==0);
        assert(ar_render_linear_romm_disposable(ctx.get(),owned.data(),count,w,h,&recipe,nullptr,&c.v)==0);
        assert(same(a.v,b.v)&&same(a.v,c.v));
        assert(ar_prepare_linear_romm_creative(prepared.data(),count,recipe.creative_temperature,recipe.creative_tint,nullptr)==0);
        assert(ar_prepare_linear_romm_rotation(prepared.data(),count,w,h,turn,nullptr)==0);
        explicitRecipe.creative_temperature=0;explicitRecipe.creative_tint=0;
        assert(ar_render_linear_romm(ctx.get(),prepared.data(),count,nw,nh,&explicitRecipe,nullptr,&preparedProof.v)==0);
        assert(same(a.v,preparedProof.v));
        assert(std::memcmp(unaltered.data(),decoded.rgb.data(),count*sizeof(float))==0);
        std::printf("actual FP32 turn=%d+creative WB+crop+overscan explicit/borrowed/disposable %dx%d exact %zu bytes\n",
            turn,a.v.width,a.v.height,a.v.byte_count);
    }
    auto cancelled=load(argv[2],opts,info);
    auto cancel=std::unique_ptr<ARCancel,decltype(&ar_cancel_destroy)>(ar_cancel_create(),ar_cancel_destroy);
    ar_cancel_request(cancel.get());Image none;
    assert(ar_render_linear_raw_consuming(ctx.get(),cancelled.get(),&recipe,cancel.get(),&none.v)==7);
    assert(!none.v.rgba&&ar_linear_raw_pixel_count(cancelled.get())==0);
    assert(ar_linear_raw_reference(cancelled.get(),nullptr,&none.v)!=0&&!none.v.rgba);
    std::puts("PASS exact orthogonal RAW render, original reference, independently turned true linear source, unchanged borrowed original, cancellation consumes only scratch");
}
