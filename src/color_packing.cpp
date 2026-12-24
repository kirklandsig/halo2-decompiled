// @flags /O2 /Gr /arch:SSE
/* COLOR_PACKING.CPP: real color to pixel32 conversion */

#include "base_definitions.h"
#include "real_math_types.h"

// @retail 0x131e50
dword __cdecl pack_color4f(const color4f *color)
{
	long b, g, r, a;
	real scale = 255.0f;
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
		fistp b
		fistp g
		fistp r
		fistp a
		mov edx, b
		mov ebx, g
		mov ecx, r
		mov eax, a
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

// @retail 0x131ed0
dword __cdecl pack_color3f(const color3f *color)
{
	real scale = 255.0f;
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

// Packs an alpha and a color of three real components into a 32 bit pixel.
// @retail 0x131f40
dword __cdecl pack_alpha_and_color3f(real alpha, const color3f *color)
{
	real scale = 255.0f;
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

// Packs an alpha into the top byte of a 32 bit pixel whose color is black.
// @retail 0x131fc0
dword __cdecl pack_alpha(real alpha)
{
	real scale = 255.0f;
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
