// @flags /O2 /arch:SSE /Gr
/* An exclusive-or checksum of a buffer, written in assembly to work on 8 bytes at a time.
   cache_copy_advance uses it to check a map that it copies to the hard disk. */

#include "base_definitions.h"
#include "checksum_mmx.h"

enum
{
	k_checksum_word_bytes = 8
};

#pragma warning(disable: 4035)

/* Returns the exclusive-or of a buffer's 8-byte words, with its two 32-bit halves exclusive-ored together.
   If the number of words is odd, the seed is mixed in too. Bytes after the last whole word do not count.
   The result is left in eax, so there is no return statement. */
// @retail 0x123110
dword __stdcall checksum_buffer_mmx(void const *buffer, dword buffer_size)
{
	byte seed[k_checksum_word_bytes];

	__asm
	{
		mov byte ptr seed[0], 0x01
		mov byte ptr seed[1], 0x02
		mov byte ptr seed[2], 0x04
		mov byte ptr seed[3], 0x08
		mov byte ptr seed[4], 0x10
		mov byte ptr seed[5], 0x20
		mov byte ptr seed[6], 0x40
		mov byte ptr seed[7], 0x80
		mov ecx, buffer_size
		shr ecx, 3
		mov ebx, buffer
		pxor mm2, mm2
		test ecx, 1
		je no_seed
		movq mm2, seed
	no_seed:
		mov eax, 0
		test ecx, ecx
		je done
	next:
		// The loop runs from the last word to the first. Prefetch 256 bytes below the word that is read next.
		prefetchnta byte ptr [ebx + ecx * 8 - 0x108]
		pxor mm2, qword ptr [ebx + ecx * 8 - 8]
		dec ecx
		jne next
	done:
		movq mm0, mm2
		punpckhdq mm0, mm0
		pxor mm0, mm2
		movd eax, mm0
		emms
	}
}

#pragma warning(default: 4035)
