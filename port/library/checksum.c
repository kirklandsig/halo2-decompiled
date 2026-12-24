/* Adler-32 for the zlib stream. The low half sums the bytes and the
   high half sums those running sums. Reduce both after each chunk. */
#include "format.h"
#include <emmintrin.h>

enum { adler_modulus = 65521, chunk_bytes = 4096 };

dword __stdcall zlib_output_checksum_update(dword checksum, const byte *buffer, dword size)
{
    if (!buffer)
        return 1;
    dword first = checksum & 0xffff;
    dword second = checksum >> 16;
    while (size) {
        /* Even all bytes set to 255 fit in the second sum over this span. */
        unsigned count = size > chunk_bytes ? chunk_bytes : size;
        size -= count;
        if (count >= 16) {
            /* In each group of 16, its first byte contributes to all
               16 running sums and its last to just one. Every byte of
               an earlier group contributes to all 16. */
            const __m128i zero = _mm_setzero_si128();
            const __m128i left = _mm_setr_epi16(16, 15, 14, 13, 12, 11, 10, 9);
            const __m128i right = _mm_setr_epi16(8, 7, 6, 5, 4, 3, 2, 1);
            __m128i sum = zero, total = zero;
            second += (count & ~15u) * first;
            do {
                __m128i v = _mm_loadu_si128((const __m128i *)buffer);
                __m128i lo = _mm_madd_epi16(_mm_unpacklo_epi8(v, zero), left);
                __m128i hi = _mm_madd_epi16(_mm_unpackhi_epi8(v, zero), right);
                total = _mm_add_epi32(total, _mm_slli_epi32(sum, 4));
                total = _mm_add_epi32(total, _mm_add_epi32(lo, hi));
                sum = _mm_add_epi32(sum, _mm_sad_epu8(v, zero));
                buffer += 16;
                count -= 16;
            } while (count >= 16);
            sum = _mm_add_epi32(sum, _mm_srli_si128(sum, 8));
            total = _mm_add_epi32(total, _mm_srli_si128(total, 8));
            total = _mm_add_epi32(total, _mm_srli_si128(total, 4));
            first += (dword)_mm_cvtsi128_si32(sum);
            second += (dword)_mm_cvtsi128_si32(total);
        }
        while (count--) {
            first += *buffer++;
            second += first;
        }
        first %= adler_modulus;
        second %= adler_modulus;
    }
    return second << 16 | first;
}
