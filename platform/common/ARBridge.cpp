/* Argentroom — non-JNI bridge to the real spectral engine. GPL-3.0-or-later. */
#include "ARBridge.h"
#include "spektra.h"
#include "profiles/profile.h"
#include "model/color_output.h"
#if defined(AR_ENABLE_RAW)
#include "raw_decoder.h"
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

struct ARProfileMeta { bool positive,monochrome; std::string targetPrint; };
struct ARContext {
    std::string assets;
    // Only profile metadata, not another copy of the large spectral arrays.
    // Accessed exclusively while the existing context render lock is held.
    std::map<std::string,ARProfileMeta> profileMeta;
    spk_engine* engine = nullptr;
    std::mutex lock;
    ~ARContext() { if(engine) spk_engine_destroy(engine); }
};
struct ARCancel { std::atomic<bool> cancelled{false}; };
struct ARLinearRaw {
#if defined(AR_ENABLE_RAW)
    argentroom::DecodedFloatBuffer rgb;
#endif
    int width=0,height=0;
};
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
namespace {
const ARProfileMeta& profile_meta(ARContext* context,const std::string& id){
    auto found=context->profileMeta.find(id);
    if(found!=context->profileMeta.end())return found->second;
    if(context->profileMeta.size()>=256)throw std::runtime_error("too many distinct profile identifiers");
    const auto loaded=spk::load_profile_file(context->assets+"/profiles/"+id+".json");
    return context->profileMeta.emplace(id,ARProfileMeta{loaded.is_positive(),loaded.is_monochrome(),loaded.target_print}).first->second;
}
// This operation uses the actual linear input; no gamma encoding, 8-bit
// conversion, or thumbnail occurs before the spectral development.
int32_t render_rgb(ARContext* context, spk_image source, const AROptions& o,
                   bool encoded_input, ARCancel* cancel, ARImage* out) {
    if(!id_ok(o.film_id)||(o.print_id&&*o.print_id&&!id_ok(o.print_id))||
        !std::isfinite(o.film_ev)||o.film_ev<-8.f||o.film_ev>8.f||
        !std::isfinite(o.print_ev)||o.print_ev<-8.f||o.print_ev>8.f||
        !std::isfinite(o.halation_amount)||o.halation_amount<0.f||o.halation_amount>4.f||
        !std::isfinite(o.headroom_ev)||o.headroom_ev<0.f||o.headroom_ev>8.f||
        !std::isfinite(o.camera_highlights)||std::abs(o.camera_highlights)>100.f||
        !std::isfinite(o.camera_shadows)||std::abs(o.camera_shadows)>100.f||
        !std::isfinite(o.camera_whites)||std::abs(o.camera_whites)>100.f||
        !std::isfinite(o.camera_blacks)||std::abs(o.camera_blacks)>100.f)
        return fail(SPK_ERR_BAD_ARGS,"invalid film recipe");
    std::lock_guard<std::mutex> guard(context->lock);
    if(cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
    const auto& film=profile_meta(context,o.film_id);
    const std::string paper=o.print_id&&*o.print_id?o.print_id:film.targetPrint;
    if(!film.positive&&!id_ok(paper.c_str()))
        return fail(SPK_ERR_PROFILE_INVALID,"negative film has no valid target print");
    if(!film.positive&&film.monochrome){
        const auto& target=profile_meta(context,paper);
        if(!target.monochrome)
            return fail(SPK_ERR_PROFILE_INVALID,"silver negative requires compatible monochrome printing stock");
    }
    spk_params p{};
    spk_default_params(&p);
    p.film_profile=o.film_id;
    p.print_profile=paper.empty()?"kodak_2383":paper.c_str();
    p.scan_film=film.positive?1:0;
    p.input_cctf_decoding=encoded_input?1:0;
    p.output_color_space=SPK_CS_SRGB;
    p.output_cctf_encoding=1;
    p.exposure_compensation_ev=o.film_ev;
    p.print_exposure=std::exp2(o.print_ev);
    p.fast_render=o.fast?1:0;
    p.grain_active=o.grain?1:0;
    p.auto_exposure=o.auto_exposure?1:0;
    p.halation_halation_amount=o.halation_amount;
    p.halation_headroom_ev=o.headroom_ev;
    p.camera_tone_highlights=o.camera_highlights;
    p.camera_tone_shadows=o.camera_shadows;
    p.camera_tone_whites=o.camera_whites;
    p.camera_tone_blacks=o.camera_blacks;
    p.gpu_export=SPK_GPU_EXPORT_OFF;
    int32_t expected_w=source.width,expected_h=source.height;
    if(o.frame_format&&*o.frame_format){
        if(!id_ok(o.frame_format)||!std::isfinite(o.frame_fog)||o.frame_fog<0||o.frame_fog>4||
           !std::isfinite(o.frame_leaks)||o.frame_leaks<0||o.frame_leaks>4)
            return fail(SPK_ERR_BAD_ARGS,"invalid physical film edge");
        p.overscan_active=1;
        p.overscan_format=o.frame_format;
        p.overscan_preserve_composition=1;
        p.overscan_fog=o.frame_fog;
        p.overscan_leaks=o.frame_leaks;
        auto rc=spk_query_film_edge_canvas(context->engine,&p,source.width,source.height,&expected_w,&expected_h);
        if(rc!=SPK_OK)return fail(rc,spk_last_error_message());
        if(expected_w<1||expected_h<1||uint64_t(expected_w)*expected_h>max_pixels)
            return fail(SPK_ERR_OOM,"physical film edge exceeds the current 24 MP canvas limit; choose a smaller source size");
    }
    ImageGuard rendered;
    auto rc=spk_simulate_cancellable(context->engine,&source,&p,&rendered.image,cancelled,cancel);
    if(rc!=SPK_OK)return fail(rc,spk_last_error_message());
    if(!rendered.image.data||rendered.image.width<1||rendered.image.height<1)
        return fail(SPK_ERR_INTERNAL,"empty film engine output");
    if(rendered.image.width!=expected_w||rendered.image.height!=expected_h)
        return fail(SPK_ERR_INTERNAL,"physical film canvas differs from the admitted geometry");
    uint64_t n=static_cast<uint64_t>(rendered.image.width)*rendered.image.height;
    if(n>max_pixels)return fail(SPK_ERR_OOM,"film output exceeds buffer limit");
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
    if(o)*o=AROptions{"fujifilm_velvia_100",nullptr,0.f,0.f,1.f,4.f,1,0,1,0.f,0.f,0.f,0.f,nullptr,0.f,0.f};
}
ARCancel* ar_cancel_create(){return new(std::nothrow) ARCancel;}
void ar_cancel_request(ARCancel* c){if(c)c->cancelled.store(true,std::memory_order_relaxed);}
void ar_cancel_destroy(ARCancel* c){delete c;}
const char* ar_last_error(){return last_error.c_str();}
void ar_image_free(ARImage* image){if(image){std::free(image->rgba);*image=ARImage{};}}
// XYZ D65 -> Bradford D50 -> ROMM, composed with the linear sRGB primaries.
// Use the same matrix on extended components. Never saturate at this boundary.
static void to_romm(float r,float g,float b,float* dst){
    dst[0]=0.529280406f*r+0.330152986f*g+0.140566608f*b;
    dst[1]=0.098366222f*r+0.873463955f*g+0.028169824f*b;
    dst[2]=0.016875341f*r+0.117659414f*g+0.865465245f*b;
}
int32_t ar_pack_linear_romm(float* rgba,size_t count){
    if(!rgba||!count||count%4||count/4>max_pixels)
        return fail(SPK_ERR_BAD_ARGS,"invalid JPEG buffer");
    for(size_t i=0;i<count/4;++i){
        const auto* s=rgba+4*i;
        if(s[3]!=1.f||!std::isfinite(s[0])||!std::isfinite(s[1])||!std::isfinite(s[2]))
            return fail(SPK_ERR_BAD_ARGS,"invalid opaque JPEG sample");
        to_romm(s[0],s[1],s[2],rgba+3*i);
    }
    last_error.clear();
    return SPK_OK;
}
int32_t ar_render_linear_romm(ARContext* context,const float* rgb,size_t count,int32_t w,int32_t h,
                              const AROptions* options,ARCancel* cancel,ARImage* out){
    if(!out)return fail(SPK_ERR_BAD_ARGS,"missing output");
    *out=ARImage{};
    if(!context||!rgb||!options||w<1||h<1||count>3*max_pixels||uint64_t(w)*h*3!=count)
        return fail(SPK_ERR_BAD_ARGS,"invalid linear RGB buffer");
    try {
        for(size_t i=0;i<count;++i){
            if((i&0x7fffu)==0&&cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
            if(!std::isfinite(rgb[i]))return fail(SPK_ERR_BAD_ARGS,"nonfinite linear sample");
        }
        // The legacy engine descriptor has a mutable pointer but reads the input only.
        return render_rgb(context,spk_image{const_cast<float*>(rgb),w,h,SPK_CS_PROPHOTO},
                          *options,false,cancel,out);
    }catch(const std::bad_alloc&){return fail(SPK_ERR_OOM,"linear RGB allocation failed");}
    catch(const std::exception& e){return fail(SPK_ERR_INTERNAL,e.what());}
    catch(...){return fail(SPK_ERR_INTERNAL,"linear RGB development failed");}
}
// Source primaries composed into extended-linear sRGB D65, following the
// primary chromaticities and transfer functions in W3C CSS Color 4 §19.
// Negative/non-displayable coordinates are intentional; never clip here.
static void jpeg_to_romm(float r,float g,float b,int encoding,float* dst){
    if(encoding==2){
        to_romm(1.22494018f*r-0.22494018f*g,
               -0.04205695f*r+1.04205695f*g,
               -0.01963755f*r-0.07863605f*g+1.09827360f*b,dst);
    }else if(encoding==3){
        to_romm(1.39835574f*r-0.39835574f*g,g,
               -0.04292899f*g+1.04292899f*b,dst);
    }else to_romm(r,g,b,dst);
}
static int32_t render_bytes(int encoding,ARContext* context,const uint8_t* rgba,size_t bytes,int32_t w,int32_t h,
                  const AROptions* options,ARCancel* cancel,ARImage* out){
    if(!out)return fail(SPK_ERR_BAD_ARGS,"missing output");
    *out=ARImage{};
    if(!context||!rgba||!options||w<1||h<1||encoding<0||encoding>3)
        return fail(SPK_ERR_BAD_ARGS,"invalid input image or encoding");
    const bool jpeg=encoding!=0;
    const uint64_t pixels=static_cast<uint64_t>(w)*static_cast<uint64_t>(h);
    if(pixels>max_pixels||pixels*4u!=bytes)
        return fail(SPK_ERR_BAD_ARGS,"invalid or excessive pixel count; choose a smaller output size");
    try {
        std::vector<float> rgb(static_cast<size_t>(pixels)*3u);
        float lut[256];
        if(jpeg)for(int i=0;i<256;++i){
            const double x=i/255.;
            lut[i]=static_cast<float>(encoding==3 ? std::pow(x,563.0/256.0)
                : (x<=0.04045 ? x/12.92 : std::pow((x+0.055)/1.055,2.4)));
        }
        for(size_t i=0;i<pixels;++i){
            if((i&0x7fffu)==0&&cancelled(cancel))return fail(SPK_ERR_CANCELLED,"render cancelled");
            if(jpeg){
                const auto* s=rgba+4*i;
                if(s[3]!=255)return fail(SPK_ERR_BAD_ARGS,"opaque JPEG required");
                jpeg_to_romm(lut[s[0]],lut[s[1]],lut[s[2]],encoding,rgb.data()+3*i);
                continue;
            }
            rgb[3*i]=rgba[4*i]/255.f;rgb[3*i+1]=rgba[4*i+1]/255.f;rgb[3*i+2]=rgba[4*i+2]/255.f;
        }
        if(jpeg)return ar_render_linear_romm(context,rgb.data(),rgb.size(),w,h,options,cancel,out);
        return render_rgb(context,spk_image{rgb.data(),w,h,SPK_CS_SRGB},*options,true,cancel,out);
    } catch(const std::bad_alloc&){return fail(SPK_ERR_OOM,"insufficient memory for this photo size");}
    catch(const std::exception& e){return fail(SPK_ERR_INTERNAL,e.what());}
    catch(...){return fail(SPK_ERR_INTERNAL,"native film render failed");}
}
int32_t ar_render(ARContext* context,const uint8_t* rgba,size_t bytes,int32_t w,int32_t h,
                  const AROptions* options,ARCancel* cancel,ARImage* out){
    return render_bytes(false,context,rgba,bytes,w,h,options,cancel,out);
}
int32_t ar_render_jpeg_srgb(ARContext* context,const uint8_t* rgba,size_t bytes,int32_t w,int32_t h,
                  const AROptions* options,ARCancel* cancel,ARImage* out){
    return render_bytes(1,context,rgba,bytes,w,h,options,cancel,out);
}
int32_t ar_render_jpeg_color(ARContext* context,const uint8_t* rgba,size_t bytes,int32_t w,int32_t h,
                    int32_t encoding,const AROptions* options,ARCancel* cancel,ARImage* out){
    if(out)*out=ARImage{};
    if(encoding<1||encoding>3)return fail(SPK_ERR_BAD_ARGS,"unsupported JPEG colour encoding");
    return render_bytes(encoding,context,rgba,bytes,w,h,options,cancel,out);
}
int32_t ar_raw_available(void) {
#if defined(AR_ENABLE_RAW)
    return 1;
#else
    return 0;
#endif
}
void ar_default_raw_options(ARRawOptions* o){
    if(o)*o=ARRawOptions{1,2'000'000,1400,0,6504.0,1.0,0};
}
int32_t ar_decode_raw_fd(int32_t source_fd,int32_t scratch_fd,
                        const ARRawOptions* raw,ARCancel* cancel,ARRawInfo* info,ARLinearRaw** out){
    if(!out)return fail(SPK_ERR_BAD_ARGS,"missing RAW output");
    *out=nullptr;if(info)*info=ARRawInfo{};
#if !defined(AR_ENABLE_RAW)
    (void)source_fd;(void)scratch_fd;(void)raw;(void)cancel;
    return fail(SPK_ERR_INTERNAL,"native RAW support is not compiled in this build");
#else
    if(source_fd<0||scratch_fd<0||source_fd==scratch_fd||!raw||
       raw->white_balance<0||raw->white_balance>4||
       !std::isfinite(raw->temperature_k)||raw->temperature_k<1000.0||raw->temperature_k>12000.0||
       !std::isfinite(raw->tint)||raw->tint<0.2||raw->tint>1.8||raw->pixel_ceiling<1||
       raw->pixel_ceiling>static_cast<int32_t>(max_pixels)||raw->edge_ceiling<1||
       raw->edge_ceiling>16000)
        return fail(SPK_ERR_BAD_ARGS,"invalid RAW request");
    try {
        if(cancelled(cancel))return fail(SPK_ERR_CANCELLED,"RAW decode cancelled");
        argentroom::DecodeOptions d;
        d.whiteBalance=static_cast<argentroom::WhiteBalanceMode>(raw->white_balance);
        d.temperatureK=raw->temperature_k;d.tint=raw->tint;
        d.halfSize=raw->preview!=0;
        d.maxLongEdge=d.halfSize?raw->edge_ceiling:0;
        d.cancelFlag=cancel?&cancel->cancelled:nullptr;
        d.inputScratchFd=scratch_fd;d.admittedBytes=raw->admitted_bytes;
        auto r=argentroom::decodeFromFd(source_fd,d);
        if(info) *info=ARRawInfo{r.width,r.height,r.descriptor.effectiveBitsPerSample,
          r.descriptor.processedBitsPerSample,static_cast<int>(r.descriptor.pixelLayout),
          static_cast<int>(r.descriptor.packing),r.descriptor.containerCompression,
          r.descriptor.halfSizeRequested?1:0,r.descriptor.outputSubsampleStep,r.status,r.librawCode};
        if(!r.ok){
            if(r.status==argentroom::SFRAW_ERR_CANCELLED)return fail(SPK_ERR_CANCELLED,r.error.c_str());
            if(r.status==argentroom::SFRAW_ERR_NO_MEMORY)return fail(SPK_ERR_OOM,r.error.c_str());
            return fail(SPK_ERR_BAD_ARGS,r.error.c_str());
        }
        if(r.width<1||r.height<1||r.rgb.size()!=static_cast<uint64_t>(r.width)*r.height*3u)
            return fail(SPK_ERR_INTERNAL,"invalid native RAW geometry");
        int w=r.width,h=r.height;
        double factor=std::min({1.,std::sqrt(double(raw->pixel_ceiling)/(double(w)*h)),
                               double(raw->edge_ceiling)/std::max(w,h)});
        int nw=std::max(1,int(std::floor(w*factor))),nh=std::max(1,int(std::floor(h*factor)));
        // Fractional-area linear resampling, no source enlargement or proxy export.
        // Integrate the source pixel square over every destination footprint.
        if(nw!=w||nh!=h){
            argentroom::DecodedFloatBuffer scaled;
            scaled.allocateUninitialized(static_cast<size_t>(nw)*nh*3u);
            for(int y=0;y<nh;++y){
                if(cancelled(cancel))return fail(SPK_ERR_CANCELLED,"RAW resize cancelled");
                const double y0=double(y)*h/nh,y1=double(y+1)*h/nh;
                for(int x=0;x<nw;++x){
                    const double x0=double(x)*w/nw,x1=double(x+1)*w/nw;
                    double sum[3]={},weight=0.;
                    for(int iy=int(y0);iy<std::min(h,int(std::ceil(y1)));++iy)
                    for(int ix=int(x0);ix<std::min(w,int(std::ceil(x1)));++ix){
                        double a=(std::min(y1,iy+1.)-std::max(y0,double(iy)))*
                                 (std::min(x1,ix+1.)-std::max(x0,double(ix)));
                        size_t i=(static_cast<size_t>(iy)*w+ix)*3;
                        for(int c=0;c<3;++c)sum[c]+=a*r.rgb[i+c];weight+=a;
                    }
                    size_t i=(static_cast<size_t>(y)*nw+x)*3;
                    for(int c=0;c<3;++c)scaled[i+c]=static_cast<float>(sum[c]/weight);
                }
            }
            r.rgb=std::move(scaled);w=nw;h=nh;
        }
        auto buffer=std::make_unique<ARLinearRaw>();
        buffer->rgb=std::move(r.rgb);buffer->width=w;buffer->height=h;
        *out=buffer.release();last_error.clear();return SPK_OK;
    }catch(const std::bad_alloc&){return fail(SPK_ERR_OOM,"insufficient memory for native RAW decode");}
    catch(const std::exception& e){return fail(SPK_ERR_INTERNAL,e.what());}
    catch(...){return fail(SPK_ERR_INTERNAL,"native RAW decode failed");}
#endif
}
void ar_linear_raw_destroy(ARLinearRaw* raw){delete raw;}
int32_t ar_render_linear_raw(ARContext* context,const ARLinearRaw* raw,const AROptions* options,
                            ARCancel* cancel,ARImage* output){
    if(!output)return fail(SPK_ERR_BAD_ARGS,"missing image output");
    *output=ARImage{};
#if defined(AR_ENABLE_RAW)
    if(!context||!raw||!options)return fail(SPK_ERR_BAD_ARGS,"missing decoded RAW or recipe");
    try{
        // Engine input is read-only, despite its legacy mutable data pointer.
        return render_rgb(context,spk_image{const_cast<float*>(raw->rgb.data()),raw->width,raw->height,SPK_CS_PROPHOTO},
                          *options,false,cancel,output);
    }catch(const std::bad_alloc&){return fail(SPK_ERR_OOM,"insufficient memory for RAW development");}
    catch(const std::exception& e){return fail(SPK_ERR_INTERNAL,e.what());}
    catch(...){return fail(SPK_ERR_INTERNAL,"RAW development failed");}
#else
    (void)context;(void)raw;(void)options;(void)cancel;
    return fail(SPK_ERR_INTERNAL,"native RAW support is not compiled in this build");
#endif
}
int32_t ar_linear_raw_reference(const ARLinearRaw* raw,ARCancel* cancel,ARImage* output){
    if(!output)return fail(SPK_ERR_BAD_ARGS,"missing reference output");
    *output=ARImage{};
#if defined(AR_ENABLE_RAW)
    if(!raw||raw->width<1||raw->height<1)return fail(SPK_ERR_BAD_ARGS,"missing RAW buffer");
    const size_t n=static_cast<size_t>(raw->width)*raw->height;
    if(n>max_pixels)return fail(SPK_ERR_OOM,"reference exceeds buffer limit");
    std::unique_ptr<uint8_t,decltype(&std::free)> rgba(static_cast<uint8_t*>(std::malloc(n*4)),&std::free);
    if(!rgba)return fail(SPK_ERR_OOM,"reference allocation failed");
    // Same D50 ProPhoto primaries and viewing-white transform as the existing
    // engine digital-intermediate route; simple SDR display encoding, no film.
    constexpr double prophoto_to_xyz[9]={0x1.986c226809d49p-1,0x1.14e3bcd35a857p-3,0x1.0068db8bac70fp-5,0x1.26e978d4fdf3bp-2,0x1.6c7e28240b780p-1,0x1.a36e2eb1c4333p-14,-0x1.529d8bce9dd8dp-60,-0x1.7d26869097f3bp-61,0x1.a6594af4f0d84p-1};
    const auto& m=spk::kXYZ_to_RGB[SPK_CS_SRGB];
    for(size_t i=0;i<n;++i){
        if((i&0x7fffu)==0&&cancelled(cancel))return fail(SPK_ERR_CANCELLED,"reference cancelled");
        double xyz[3]={};
        for(int j=0;j<3;++j)for(int c=0;c<3;++c)xyz[j]+=prophoto_to_xyz[j*3+c]*raw->rgb[i*3+c];
        for(int j=0;j<3;++j){
            double v=0;for(int c=0;c<3;++c)v+=m[j*3+c]*xyz[c];
            rgba.get()[i*4+j]=display_byte(spk::srgb_cctf_encode(static_cast<float>(std::max(0.,v))));
        }
        rgba.get()[i*4+3]=255;
    }
    *output=ARImage{rgba.release(),raw->width,raw->height,n*4};last_error.clear();return SPK_OK;
#else
    (void)raw;(void)cancel;return fail(SPK_ERR_INTERNAL,"native RAW support is not compiled in this build");
#endif
}
int32_t ar_render_raw_fd(ARContext* context,int32_t source_fd,int32_t scratch_fd,
                        const ARRawOptions* raw,const AROptions* options,
                        ARCancel* cancel,ARRawInfo* info,ARImage* out){
    if(!out)return fail(SPK_ERR_BAD_ARGS,"missing image output");
    *out=ARImage{};
    ARLinearRaw* decoded=nullptr;
    int32_t status=ar_decode_raw_fd(source_fd,scratch_fd,raw,cancel,info,&decoded);
    std::unique_ptr<ARLinearRaw> guard(decoded);
    return status==SPK_OK?ar_render_linear_raw(context,decoded,options,cancel,out):status;
}
}
