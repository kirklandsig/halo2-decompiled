/* Provides wrappers for x86_in_c_test.cpp to test each assembly block in BLOCKS and its replacement.
   IN selects the generated .call file on every processor or the .inc file on 32-bit x86.
   CALLED selects the wrapper for product. Local names must match BLOCKS in x86_in_c_test.py.
   A wrapper with a result type and no return statement gets its answer from the included text.
   The assembly leaves it in eax, and the replacement has a return statement of its own.
   The points block leaves eax unset when count is zero or negative. */

#include "../../include/base/math/estimate_instructions.h"  /* names in the blocks: the plain instructions here */

BLOCK long real_to_long(real value)
{
	long result;
#include IN(real_to_long)
	return result;
}
BLOCK long real_truncate(real value)
{
#include IN(real_truncate)
}
BLOCK long floor_to_long(real value)
{
	static real zero = 0.0f;
#include IN(floor_to_long)
}
BLOCK long first_bit(dword mask)
{
	long result;
#include IN(first_bit)
	return result;
}
BLOCK long first_bit_or_none(dword mask)
{
	long result;
#include IN(first_bit_or_none)
	return result;
}
BLOCK long highest_bit(dword value)
{
	long result = -1;
	if (value)
	{
#include IN(highest_bit)
	}
	return result;
}
BLOCK real inverse_sqrt(real value)
{
	real result;
#include IN(inverse_sqrt)
	return result;
}
BLOCK real reciprocal(real value)
{
	real result;
#include IN(reciprocal)
	return result;
}
BLOCK dword pack_alpha(real alpha)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_alpha)
	return pixel;
}
BLOCK dword pack_color3f(real const *color)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_color3f)
	return pixel;
}
BLOCK dword pack_alpha3f(real alpha, real const *color)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_alpha3f)
	return pixel;
}
BLOCK dword pack_color4f(real const *color)
{
	long b, g, r, a;
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_color4f)
	return pixel;
}
/* Return a packed color blended from first toward second by the fraction t.
   The block represents 1.0 as 2^14. It keeps the high half of each product.
   Each of the four 16-bit color values still has one fractional bit.
   Add one to each value before shifting right to round to the nearest integer. */
BLOCK dword pixel32(real t, dword second, dword first)
{
	static real scale = 16384.0f;
	__int64 zero = 0;
	__int64 rounding = 0x0001000100010001;
#include IN(pixel32)
}
BLOCK dword checksum(void const *buffer, dword count)
{
	byte seed[8];
#include IN(checksum)
}
BLOCK real dot9(real const *a, real const *b)
{
	real result;
#include IN(dot9)
	return result;
}
/* Both forms return the squared distance between two 3D points. */
BLOCK real squared_distance(real const *a, real const *b)
{
	real squared;
	real *result = &squared;
#include IN(squared_distance)
	return squared;
}
BLOCK long points(real const *matrix, long count, real const *source, real *destination)
{
#include IN(points)
}
/* Multiply matrices a and b and store the product in result.
   The assembly reads its arguments from the __fastcall registers and stack
   and ends with ret 4. It needs a naked wrapper so the compiler leaves the
   stack setup and return to the assembly. The replacement needs no such wrapper. */
#if CALLED
BLOCK long product(real const *a, real const *b, real *result)
#else
__attribute__((naked, noinline)) static int __fastcall product(real const *a, real const *b, real *result)
#endif
{
#include IN(product)
}
BLOCK void to_matrix(real *matrix, real const *orientation)
{
	static real epsilon = 0.0001f, one = 1.0f;
	__attribute__((aligned(16))) static dword sign[4] = {0x80000000, 0, 0, 0x80000000};
#include IN(to_matrix)
}
BLOCK void between(real const *a, real const *b, real t, real *result)
{
#include IN(between)
}
BLOCK void load(void const *packed, real *result)
{
#include IN(load)
}
BLOCK void blend_macro(void const *a, void const *b, real t0, real t1, real *result)
{
#include IN(blend_macro)
}
BLOCK void shorter(real *destination, real const *source, real fraction)
{
	__attribute__((aligned(16))) static dword sign[4] = {0x80000000, 0, 0, 0};
#include IN(shorter)
}
BLOCK void multiply(real const *a, real const *b, real *result)
{
	__attribute__((aligned(16))) dword sign[4] = {0, 0, 0, 0x80000000};
#include IN(multiply)
}
