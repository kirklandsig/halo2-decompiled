/* port/compat/x86_in_c_test_blocks.h: a function around each of the game's
   assembly blocks, for x86_in_c_test.cpp, which includes this twice: once with
   the blocks of the game's source (CALLED 0), and once with what
   port/compat/not_x86/source.py puts in their place (CALLED 1).
   x86_in_c_test.py writes the files that IN names. The names of variables and
   labels in them are this file's, not the source's: its BLOCKS gives each block
   and call the ones that stand here. */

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
BLOCK real inverse_sqrt_two_ways(real value)
{
	real result;
#include IN(inverse_sqrt_two_ways)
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
BLOCK real distance(real const *a, real const *b)
{
	real squared;
	real *result = &squared;
#include IN(distance)
	return squared;
}
BLOCK long points(real const *matrix, long count, real const *source, real *destination)
{
#include IN(points)
}
/* the block is a whole function without a frame: it ends itself */
#if CALLED
BLOCK long product(real const *a, real const *b, real *result)
#else
__attribute__((naked, noinline)) static int __fastcall product(real const *a, real const *b, real *result)
#endif
{
#include IN(product)
}
BLOCK void to_matrix(real *matrix, real const *rotation)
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
BLOCK void load_macro(void const *packed, real *result)
{
#include IN(load_macro)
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
