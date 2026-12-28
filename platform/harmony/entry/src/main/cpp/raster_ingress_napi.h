// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ARGENTROOM_HARMONY_RASTER_INGRESS_NAPI_H
#define ARGENTROOM_HARMONY_RASTER_INGRESS_NAPI_H
#include "raster_ingress.h"
#include <cmath>
#include <new>
namespace ar_harmony {
inline uint32_t raster_integer(napi_env env,napi_value arg,uint32_t upper){
    double n=0;
    if(napi_get_value_double(env,arg,&n)!=napi_ok||!std::isfinite(n)||
       n<1||n>upper||std::floor(n)!=n)throw std::runtime_error("invalid RGBA layout number");
    return uint32_t(n);
}
/** Only used by the decoder with a private, fresh ArrayBuffer. Synchronous
 * access never retains JS pointers across an async work/GC boundary. A compact
 * buffer is modified in place and returned; padded buffers need one compact
 * destination, allocated before touching the source. */
inline napi_value normalize_raster(napi_env env,napi_callback_info call){
    try{
        size_t count=5;
        napi_value a[5];
        if(napi_get_cb_info(env,call,&count,a,nullptr,nullptr)!=napi_ok||count!=5)
            throw std::runtime_error("expected private RGBA buffer and geometry");
        const auto width=raster_integer(env,a[1],16000),height=raster_integer(env,a[2],16000);
        const auto stride=raster_integer(env,a[3],16000*4+4096);
        bool straight=false;
        if(napi_get_value_bool(env,a[4],&straight)!=napi_ok)throw std::runtime_error("invalid alpha policy");
        // Some Node runtimes accept SharedArrayBuffer in get_arraybuffer_info;
        // a shared cross-thread object cannot satisfy this private mutation
        // contract even if it has the right byte length.
        bool privateArray=false;
        if(napi_is_arraybuffer(env,a[0],&privateArray)!=napi_ok||!privateArray)
            throw std::runtime_error("RGBA storage must be a private ArrayBuffer");
        size_t size=0;void* ptr=nullptr;
        if(napi_get_arraybuffer_info(env,a[0],&ptr,&size)!=napi_ok||!ptr)
            throw std::runtime_error("missing RGBA bytes");
        const auto layout=validate_rgba_layout(size,width,height,stride);
        napi_value result=a[0];void* output=ptr;
        if(layout.source_stride!=layout.row_bytes){
            if(napi_create_arraybuffer(env,layout.compact_bytes,&output,&result)!=napi_ok||!output)
                throw std::bad_alloc();
        }
        normalize_rgba(static_cast<const uint8_t*>(ptr),static_cast<uint8_t*>(output),layout,straight);
        return result;
    }catch(const std::exception& e){
        bool pending=false;
        if(napi_is_exception_pending(env,&pending)==napi_ok&&!pending)
            napi_throw_error(env,nullptr,e.what());
        return nullptr;
    }
}
}
#endif
