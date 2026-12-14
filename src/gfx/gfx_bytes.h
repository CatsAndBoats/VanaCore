/* A draw's blocks of bytes moved, cleared and compared: for what every draw does (d3d8.c build_draw, gfx_dispatch_runs.h,
 * gfx_d3d12.c draw_encode).
 *
 * Why (issue #60): a 32-bit build's memcpy, memset and memcmp, and the rep movs the compiler makes of a structure's copy, cost
 * more to start than a draw's few hundred bytes take to move. Timed on their own (Core Ultra 9 275HX, 2026-12-14): the uniforms'
 * 976 bytes into write-combined memory, where the upload ring is, 120 ns by memcpy and 22 by gfx_bytes_upload; two draws' 976
 * bytes compared, 56 ns by memcmp and 15 by gfx_bytes_same. memcpy between ordinary memory is as good from a kilobyte or so on,
 * and memcpy into the ring from 2 to 4 KB (a mesh's vertices): those are left to it.
 *
 * The same bytes come out of each as of the library's. */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(_M_IX86) || defined(_M_X64) || defined(__SSE2__)
#define GFX_BYTES_SSE 1
#include <emmintrin.h>
#endif

/* n bytes into write-combined memory (the upload ring's): past the caches, a line at a time */
static inline void gfx_bytes_upload(void* to, const void* from, size_t n)
{
    uint8_t* t = (uint8_t*)to;
    const uint8_t* f = (const uint8_t*)from;
#ifdef GFX_BYTES_SSE
    if (n >= 512 && n < 4096 && !((uintptr_t)t & 15))
        for (; n >= 64; t += 64, f += 64, n -= 64)
        {
            const __m128i a = _mm_loadu_si128((const __m128i*)f), b = _mm_loadu_si128((const __m128i*)(f + 16));
            const __m128i c = _mm_loadu_si128((const __m128i*)(f + 32)), d = _mm_loadu_si128((const __m128i*)(f + 48));
            _mm_stream_si128((__m128i*)t, a), _mm_stream_si128((__m128i*)(t + 16), b);
            _mm_stream_si128((__m128i*)(t + 32), c), _mm_stream_si128((__m128i*)(t + 48), d);
        }
#endif
    if (n)
        memcpy(t, f, n);
}

/* n bytes, a structure's: a few hundred at most */
static inline void gfx_bytes_copy(void* to, const void* from, size_t n)
{
#ifdef GFX_BYTES_SSE
    uint8_t* t = (uint8_t*)to;
    const uint8_t* f = (const uint8_t*)from;
    size_t i = 0;
    for (; i + 16 <= n; i += 16)
        _mm_storeu_si128((__m128i*)(t + i), _mm_loadu_si128((const __m128i*)(f + i)));
    for (; i + 4 <= n; i += 4)
        _mm_store_ss((float*)(t + i), _mm_load_ss((const float*)(f + i)));
    for (; i < n; ++i)
        t[i] = f[i];
#else
    memcpy(to, from, n);
#endif
}

/* n bytes zeroed, a structure's: a few hundred at most */
static inline void gfx_bytes_clear(void* to, size_t n)
{
#ifdef GFX_BYTES_SSE
    uint8_t* t = (uint8_t*)to;
    const __m128i zero = _mm_setzero_si128();
    size_t i = 0;
    for (; i + 16 <= n; i += 16)
        _mm_storeu_si128((__m128i*)(t + i), zero);
    for (; i + 4 <= n; i += 4)
        _mm_store_ss((float*)(t + i), _mm_setzero_ps());
    for (; i < n; ++i)
        t[i] = 0;
#else
    memset(to, 0, n);
#endif
}

/* 1 when n bytes are alike, 64 at a time */
static inline int gfx_bytes_same(const void* a, const void* b, size_t n)
{
#ifdef GFX_BYTES_SSE
    const uint8_t *p = (const uint8_t*)a, *q = (const uint8_t*)b;
    for (; n >= 64; p += 64, q += 64, n -= 64)
    {
        const __m128i w = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)p), _mm_loadu_si128((const __m128i*)q));
        const __m128i x = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)(p + 16)), _mm_loadu_si128((const __m128i*)(q + 16)));
        const __m128i y = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)(p + 32)), _mm_loadu_si128((const __m128i*)(q + 32)));
        const __m128i z = _mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)(p + 48)), _mm_loadu_si128((const __m128i*)(q + 48)));
        if (_mm_movemask_epi8(_mm_and_si128(_mm_and_si128(w, x), _mm_and_si128(y, z))) != 0xFFFF)
            return 0;
    }
    for (; n >= 16; p += 16, q += 16, n -= 16)
        if (_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_loadu_si128((const __m128i*)p), _mm_loadu_si128((const __m128i*)q))) != 0xFFFF)
            return 0;
    for (; n; ++p, ++q, --n)
        if (*p != *q)
            return 0;
    return 1;
#else
    return !memcmp(a, b, n);
#endif
}
