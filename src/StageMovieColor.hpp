#pragma once
#include <immintrin.h>
namespace GakuStage {
// Source-resolution RGBA to limited range BT.601 I420, with 2x2 chroma averaging.
// This runs on the conversion worker. No SIMD requirement on the normal RGBA path.
struct MovieColor {
    static bool Supported(unsigned w,unsigned h){
        return w%8==0 && h%2==0 && IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE);
    }
    static __m256i Dot(__m256i rb,__m256i ga,int r,int g,int b){
        const auto pair=_mm256_set1_epi32(static_cast<int>((unsigned(b)<<16)|(unsigned(r)&65535)));
        return _mm256_add_epi32(_mm256_madd_epi16(rb,pair),
            _mm256_madd_epi16(ga,_mm256_set1_epi32(g&65535)));
    }
    static __m256i Luma(__m256i rb,__m256i ga){
        return _mm256_srli_epi32(_mm256_add_epi32(Dot(rb,ga,4207,8260,1604),
            _mm256_set1_epi32((16<<14)+8192)),14);
    }
    static __m128i Bytes(__m256i x){
        const auto words=_mm_packs_epi32(_mm256_castsi256_si128(x),_mm256_extracti128_si256(x,1));
        return _mm_packus_epi16(words,words);
    }
    __declspec(noinline) static void Pack(const uint8_t* rgba,uint8_t* dst,unsigned w,unsigned h){
        auto* u=dst+size_t(w)*h;
        auto* v=u+size_t(w)*h/4;
        const auto mask=_mm256_set1_epi16(255);
        for(unsigned y=0;y<h;y+=2){
            for(unsigned x=0;x<w;x+=8){
                const auto i=size_t(y)*w+x;
                const auto a=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rgba+i*4));
                const auto b=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rgba+(i+w)*4));
                const auto ra=_mm256_and_si256(a,mask),rb=_mm256_and_si256(b,mask);
                const auto ga=_mm256_srli_epi16(a,8),gb=_mm256_srli_epi16(b,8);
                _mm_storel_epi64(reinterpret_cast<__m128i*>(dst+i),Bytes(Luma(ra,ga)));
                _mm_storel_epi64(reinterpret_cast<__m128i*>(dst+i+w),Bytes(Luma(rb,gb)));
                const auto redBlue=_mm256_add_epi16(ra,rb),greenAlpha=_mm256_add_epi16(ga,gb);
                auto uv=_mm256_hadd_epi32(Dot(redBlue,greenAlpha,-2428,-4768,7196),
                                          Dot(redBlue,greenAlpha,7196,-6026,-1170));
                uv=_mm256_srli_epi32(_mm256_add_epi32(uv,_mm256_set1_epi32((128<<16)+32768)),16);
                const auto bytes=Bytes(_mm256_permute4x64_epi64(uv,0xd8));
                const auto j=(size_t(y/2)*w+x)/2;
                _mm_storeu_si32(u+j,bytes);
                _mm_storeu_si32(v+j,_mm_srli_si128(bytes,4));
            }
        }
        _mm256_zeroupper();
    }
};
}
