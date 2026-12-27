/* Argentroom — non-JNI bridge to the real spectral engine. GPL-3.0-or-later. */
#include "ARBridge.h"
#include "spektra.h"
#include "profiles/profile.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

struct ARContext {
    std::string assets;
    spk_engine* engine = nullptr;
    std::mutex lock;
    ~ARContext() { if(engine) spk_engine_destroy(engine); }
};
struct ARCancel { std::atomic<bool> cancelled{false}; };
namespace {
thread_local std::string last_error;
constexpr uint64_t max_pixels = 24'000'000u;
int32_t fail(int32_t code,const char* error) {
    last_error=error?error:"native film engine failure";return code;
}
bool id_ok(const char* s) {
    if(!s) return false;
    size_t n=0;
    for(;n<=100 && s[n];++n) {
        const unsigned char c=s[n];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))
            return false;
    }
    return n>0&&n<=100;
}
int cancelled(void* p) {
    return p && static_cast<ARCancel*>(p)->cancelled.load(std::memory_order_relaxed);
}
struct ImageGuard {
    spk_image image{};
    ~ImageGuard(){spk_image_free(&image);}
};
uint8_t display_byte(float v) {
    if(!std::isfinite(v)) return 0;
    return static_cast<uint8_t>(std::lround(std::clamp(v,0.f,1.f)*255.f));
}
}
extern "C" {
ARContext* ar_create(const char* dir) {
    try {
        if(!dir || !*dir){fail(SPK_ERR_BAD_ARGS,"missing bundled engine assets");return nullptr;}
        auto context=std::make_unique<ARContext>();
        context->assets=dir;
        auto rc=spk_engine_create(dir,&context->engine);
        if(rc!=SPK_OK){fail(rc,spk_last_error_message());return nullptr;}
        last_error.clear();return context.release();
    } catch(const std::bad_alloc&){fail(SPK_ERR_OOM,"engine allocation failed");return nullptr;}
    catch(const std::exception& e){fail(SPK_ERR_INTERNAL,e.what());return nullptr;}
    catch(...){fail(SPK_ERR_INTERNAL,"engine initialization failed");return nullptr;}
}
void ar_destroy(ARContext* c){delete c;}
void ar_default_options(AROptions* o){
    if(o)*o=AROptions{"fujifilm_velvia_100",nullptr,0.f,0.f,1.f,4.f,1,0,1};
}
ARCancel* ar_cancel_create(){return new(std::nothrow) ARCancel;}
void ar_cancel_request(ARCancel* c){if(c)c->cancelled.store(true,std::memory_order_relaxed);}
void ar_cancel_destroy(ARCancel* c){delete c;}
const char* ar_last_error(){return last_error.c_str();}
void ar_image_free(ARImage* image){if(image){std::free(image->rgba);*image=ARImage{};}}
int32_t ar_render(ARContext* context,const uint8_t* rgba,size_t bytes,int32_t w,int32_t h,
                  const AROptions* options,ARCancel* cancel,ARImage* out){
    if(!out)return fail(SPK_ERR_BAD_ARGS,"missing output");
    *out=ARImage{};
    if(!context||!rgba||!options||w<1||h<1)
        return fail(SPK_ERR_BAD_ARGS,"invalid input image");
    const uint64_t pixels=static_cast<uint64_t>(w)*static_cast<uint64_t>(h);
    if(pixels>max_pixels||pixels*4u!=bytes)
        return fail(SPK_ERR_BAD_ARGS,"invalid or excessive pixel count; choose a smaller output size");
    const auto& o=*options;
    if(!id_ok(o.film_id)||(o.print_id&&*o.print_id&&!id_ok(o.print_id))||
        !std::isfinite(o.film_ev)||o.film_ev<-8.f||o.film_ev>8.f||
        !std::isfinite(o.print_ev)||o.print_ev<-8.f||o.print_ev>8.f||
        !std::isfinite(o.halation_amount)||o.halation_amount<0.f||o.halation_amount>4.f||
        !std::isfinite(o.headroom_ev)||o.headroom_ev<0.f||o.headroom_ev>8.f)
        return fail(SPK_ERR_BAD_ARGS,"invalid film recipe");
    try {
        std::lock_guard<std::mutex> guard(context->lock);
        if(cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
        const auto film=spk::load_profile_file(context->assets+"/profiles/"+o.film_id+".json");
        const std::string paper=o.print_id&&*o.print_id?o.print_id:film.target_print;
        if(!film.is_positive()&&!id_ok(paper.c_str()))
            return fail(SPK_ERR_PROFILE_INVALID,"negative film has no valid target print");
        spk_params p{};
        spk_default_params(&p);
        p.film_profile=o.film_id;
        p.print_profile=paper.empty()?"kodak_2383":paper.c_str();
        p.scan_film=film.is_positive()?1:0;
        p.input_cctf_decoding=1; // source bytes are encoded sRGB, unlike a scene-linear RAW
        p.output_color_space=SPK_CS_SRGB;
        p.output_cctf_encoding=1;
        p.exposure_compensation_ev=o.film_ev;
        p.print_exposure=std::exp2(o.print_ev);
        p.fast_render=o.fast?1:0;
        p.grain_active=o.grain?1:0;
        p.auto_exposure=o.auto_exposure?1:0;
        p.halation_halation_amount=o.halation_amount;
        p.halation_headroom_ev=o.headroom_ev;
        p.gpu_export=SPK_GPU_EXPORT_OFF;
        std::vector<float> rgb(static_cast<size_t>(pixels)*3u);
        for(size_t i=0;i<pixels;++i){
            if((i&0x7fffu)==0&&cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
            rgb[3*i]=rgba[4*i]/255.f;rgb[3*i+1]=rgba[4*i+1]/255.f;rgb[3*i+2]=rgba[4*i+2]/255.f;
        }
        spk_image source{rgb.data(),w,h,SPK_CS_SRGB};
        ImageGuard rendered;
        auto rc=spk_simulate_cancellable(context->engine,&source,&p,&rendered.image,cancelled,cancel);
        if(rc!=SPK_OK)return fail(rc,spk_last_error_message());
        if(!rendered.image.data||rendered.image.width<1||rendered.image.height<1)
            return fail(SPK_ERR_INTERNAL,"empty film engine output");
        uint64_t n=static_cast<uint64_t>(rendered.image.width)*rendered.image.height;
        if(n>max_pixels)return fail(SPK_ERR_OOM,"film output exceeds buffer limit");
        std::vector<float>().swap(rgb); // input no longer needed; lower output allocation peak
        std::unique_ptr<uint8_t,decltype(&std::free)> encoded(static_cast<uint8_t*>(std::malloc(n*4u)),&std::free);
        if(!encoded)return fail(SPK_ERR_OOM,"display image allocation failed");
        for(size_t i=0;i<n;++i){
            if((i&0x7fffu)==0&&cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
            encoded.get()[4*i]=display_byte(rendered.image.data[3*i]);
            encoded.get()[4*i+1]=display_byte(rendered.image.data[3*i+1]);
            encoded.get()[4*i+2]=display_byte(rendered.image.data[3*i+2]);
            encoded.get()[4*i+3]=255;
        }
        *out=ARImage{encoded.release(),rendered.image.width,rendered.image.height,static_cast<size_t>(n)*4u};
        last_error.clear();return SPK_OK;
    } catch(const std::bad_alloc&){return fail(SPK_ERR_OOM,"insufficient memory for this photo size");}
    catch(const std::exception& e){return fail(SPK_ERR_INTERNAL,e.what());}
    catch(...){return fail(SPK_ERR_INTERNAL,"native film render failed");}
}
}
