/* Adler-32 checksums the unpacked bytes of a zlib stream (RFC 1950).
   The low half starts at 1 and adds each byte. The high half starts at 0
   and adds the new low half after each byte. Both sums are modulo 65521. */
#include "format.h"
#include <emmintrin.h>

enum { adler_modulus = 65521, chunk_bytes = 4096 };

/* Continue checksum over size bytes of buffer. A NULL buffer returns the
   initial checksum, 1. */
dword __stdcall zlib_output_checksum_update(dword checksum, const byte *buffer, dword size)
{
	if (!buffer)
		return 1;
	dword first = checksum & 0xffff;
	dword second = checksum >> 16;
	while (size) {
		/* Reduce both sums every 4096 bytes so even a run of 255s fits in 32 bits. */
		unsigned count = size > chunk_bytes ? chunk_bytes : size;
		size -= count;
		if (count >= 16) {
			/* Each group adds 16 running sums to second. The bytes in
			   this group have weights 16 down to 1. Every earlier byte
			   contributes 16 times, as does the incoming value of first. */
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
			/* Combine the two partial sums in sum and the four in total. */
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
