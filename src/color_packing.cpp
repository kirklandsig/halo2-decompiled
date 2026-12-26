// @flags /O2 /Gr /arch:SSE
// Turns colors with components from 0 to 1 into 32 bit pixels: 8 bits each for alpha, red, green and blue,
// with alpha on top. Nothing is clamped, so the caller keeps the components in range.

#include "base_definitions.h"
#include "real_math_types.h"
#include "color_packing.h"

#define k_color_channel_scale 255.0f

/* The blocks keep plain numbers: the port for other processors knows each block by its text
   (port/compat/not_x86/source.py). A pixel has blue in its lowest byte, then green, red and alpha. */

// Packs alpha, red, green and blue into a 32-bit pixel. It combines the rounded components
// without masks. Out-of-range RGB values can set bits in higher bytes.
// @retail 0x131e50
dword __cdecl pack_color4f(const color4f *color)
{
	long blue, green, red, alpha;
	real scale = k_color_channel_scale;
	dword pixel = 0;

	__asm
	{
		mov edx, color
		fld dword ptr [edx]
		fld dword ptr [edx + 4]
		fld dword ptr [edx + 8]
		fld dword ptr [edx + 12]
		fld scale
		fmul st(4), st(0)
		fmul st(3), st(0)
		fmul st(2), st(0)
		fmulp st(1), st(0)
		fistp blue
		fistp green
		fistp red
		fistp alpha
		mov edx, blue
		mov ebx, green
		mov ecx, red
		mov eax, alpha
		shl ebx, 8
		shl ecx, 0x10
		shl eax, 0x18
		or edx, ebx
		or edx, ecx
		or edx, eax
		mov pixel, edx
	}
	return pixel;
}

// Packs a color with a zero alpha byte. Each component keeps only its low 8 bits.
// @retail 0x131ed0
dword __cdecl pack_color3f(const color3f *color)
{
	real scale = k_color_channel_scale;
	dword pixel = 0;

	__asm
	{
		mov edx, color
		fld dword ptr [edx]
		fld dword ptr [edx + 4]
		fld dword ptr [edx + 8]
		fld scale
		fmul st(3), st(0)
		fmul st(2), st(0)
		fmulp st(1), st(0)
		fistp pixel
		and pixel, 0xff
		mov edx, pixel
		fistp pixel
		and pixel, 0xff
		shl pixel, 8
		or edx, pixel
		fistp pixel
		and pixel, 0xff
		shl pixel, 0x10
		or edx, pixel
		mov pixel, edx
	}
	return pixel;
}

// Packs an RGB color and a separate alpha value into a 32-bit pixel.
// Only the low eight bits of each rounded component reach the pixel.
// @retail 0x131f40
dword __cdecl pack_alpha_and_color3f(real alpha, const color3f *color)
{
	real scale = k_color_channel_scale;
	dword pixel = 0;

	__asm
	{
		mov edx, color
		fld alpha
		fld dword ptr [edx]
		fld dword ptr [edx + 4]
		fld dword ptr [edx + 8]
		fld scale
		fmul st(4), st(0)
		fmul st(3), st(0)
		fmul st(2), st(0)
		fmulp st(1), st(0)
		fistp pixel
		and pixel, 0xff
		mov edx, pixel
		fistp pixel
		and pixel, 0xff
		shl pixel, 8
		or edx, pixel
		fistp pixel
		and pixel, 0xff
		shl pixel, 0x10
		or edx, pixel
		fistp pixel
		shl pixel, 0x18
		or edx, pixel
		mov pixel, edx
	}
	return pixel;
}

// Packs alpha into the high byte of a black pixel.
// @retail 0x131fc0
dword __cdecl pack_alpha(real alpha)
{
	real scale = k_color_channel_scale;
	dword pixel = 0;

	__asm
	{
		fld alpha
		fld scale
		fmulp st(1), st(0)
		fistp pixel
		shl pixel, 0x18
	}
	return pixel;
}
