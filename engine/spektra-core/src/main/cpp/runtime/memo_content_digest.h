// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ARGENTROOM_MEMO_CONTENT_DIGEST_H
#define ARGENTROOM_MEMO_CONTENT_DIGEST_H
#include <cstdint>
#include <cstddef>
#include <cstring>
#ifdef SPK_RESEARCH_MEMO_XXH128
// Independent host experiment only. Supply the original pinned BSD-2-Clause
// xxHash 0.8.3 header and its license with the compiler include path.
// No production build system imports it or enables this macro.
#define XXH_INLINE_ALL
#include <xxhash.h>
static_assert(XXH_VERSION_NUMBER==803,"research hash version must be exact");
#endif

namespace spk::memo {
struct Digest{
    uint64_t low=0;
#ifdef SPK_RESEARCH_MEMO_XXH128
    uint64_t high=0;
#endif
    bool operator==(const Digest& other)const noexcept{
        return low==other.low
#ifdef SPK_RESEARCH_MEMO_XXH128
            && high==other.high
#endif
            ;
    }
};
inline uint64_t fnv1a64(uint64_t h,const void* data,size_t bytes)noexcept{
    const auto* p=static_cast<const unsigned char*>(data);
    for(size_t i=0;i<bytes;i++){
        h^=static_cast<uint64_t>(p[i]);
        h*=0x100000001b3ULL;
    }
    return h;
}
inline Digest content(const void* data,size_t bytes)noexcept{
#ifdef SPK_RESEARCH_MEMO_XXH128
    const auto h=XXH3_128bits(data,bytes);
    return {h.low64,h.high64};
#else
    return {fnv1a64(0xcbf29ce484222325ULL,data,bytes)};
#endif
}
// Preserve the full ordered field list. The candidate uses two independent
// 64-bit words of the full input digest as its prefix, then a fresh streaming
// 128-bit hash over the complete parameters. It is a full-byte non-cryptographic
// cache fingerprint, not a content signature or a file authorization mechanism.
class Builder{
public:
    explicit Builder(Digest digest)noexcept{
#ifdef SPK_RESEARCH_MEMO_XXH128
        XXH3_INITSTATE(&state_);
        (void)XXH3_128bits_reset(&state_);
        const uint64_t seed[]={digest.low,digest.high};
        fold(seed,sizeof(seed));
#else
        state_=digest.low;
#endif
    }
    void fold(const void* data,size_t bytes)noexcept{
#ifdef SPK_RESEARCH_MEMO_XXH128
        if(bytes)(void)XXH3_128bits_update(&state_,data,bytes);
#else
        state_=fnv1a64(state_,data,bytes);
#endif
    }
    void text(const char* s)noexcept{
        const uint64_t bytes=s?std::strlen(s):0;
#ifdef SPK_RESEARCH_MEMO_XXH128
        // Delimit adjacent variable-length profile IDs; the legacy branch
        // intentionally preserves its prior exact FNV stream for A/B.
        fold(&bytes,sizeof(bytes));
#endif
        if(bytes)fold(s,static_cast<size_t>(bytes));
    }
    Digest finish()const noexcept{
#ifdef SPK_RESEARCH_MEMO_XXH128
        const auto h=XXH3_128bits_digest(&state_);
        return {h.low64,h.high64};
#else
        return {state_};
#endif
    }
private:
#ifdef SPK_RESEARCH_MEMO_XXH128
    XXH3_state_t state_;
#else
    uint64_t state_=0;
#endif
};
}
#endif
