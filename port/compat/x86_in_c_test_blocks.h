/* port/compat/x86_in_c_test_blocks.h: a function around each of the game's
   assembly blocks, with the variables it names, for x86_in_c_test.cpp, which
   includes this twice: once with the blocks as the game's source has them
   (CALLED 0), and once with what port/compat/not_x86/source.py puts in their
   place (CALLED 1), so that each call is held to its block with the names it
   uses in the game. x86_in_c_test.py writes the files that IN names. */

BLOCK long real_to_long(real value)
{
	long result;
#include IN(real_to_long)
	return result;
}
BLOCK long real_truncate(real x)
{
#include IN(real_truncate)
}
BLOCK long floor_to_long(real value)
{
#include IN(floor_to_long)
}
BLOCK long first_bit(dword mask)
{
	long result;
#include IN(first_bit)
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
BLOCK real inverse_sqrt(real squared)
{
	real inverse;
#include IN(inverse_sqrt)
	return inverse;
}
#include IN(macros)
BLOCK real reciprocal(real x)
{
	real r;
	RECIPROCAL(r, x);
	return r;
}
BLOCK dword pack_color4f(color4f const *color)
{
	long b, g, r, a;
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_color4f)
	return pixel;
}
BLOCK dword ribbon_pixel(color4f const *color)
{
	long b, g, r, a;
	real scale = 255.0f;
	dword pixel = 0;
#include IN(ribbon_pixel)
	return pixel;
}
BLOCK dword pack_color3f(color3f const *color)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_color3f)
	return pixel;
}
BLOCK dword pack_alpha3f(real alpha, color3f const *color)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_alpha3f)
	return pixel;
}
BLOCK dword pack_alpha(real alpha)
{
	real scale = 255.0f;
	dword pixel = 0;
#include IN(pack_alpha)
	return pixel;
}
BLOCK dword pixel32(real t, dword second, dword first)
{
	__int64 zero = 0;
	__int64 rounding = 0x0001000100010001;
#include IN(pixel32)
}
BLOCK dword checksum(void const *buffer, dword buffer_size)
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
BLOCK real distance(point3f const *first_point, point3f const *second_point)
{
	real distance_squared;
	real *distance_squared_address = &distance_squared;
#include IN(distance)
	return distance_squared;
}
BLOCK long points(transform4x3f const *matrix, long count, point3f const *source, point3f *destination)
{
#include IN(points)
}
/* the block is a whole function without a frame: it ends itself. Its call is
   the whole function */
#if CALLED
#define matrix4x3_concatenate __attribute__((noinline)) product
static
#include IN(product)
#undef matrix4x3_concatenate
#else
__attribute__((naked, noinline)) static int __fastcall product(transform4x3f const *a, transform4x3f const *b,
	transform4x3f *result)
{
#include IN(product)
}
#endif
BLOCK void to_matrix(transform4x3f *out, rigid_transform_scaled const *orientation)
{
	static real epsilon = 0.0001f;
#include IN(to_matrix)
}
BLOCK void between(quaternionf const *a, quaternionf const *b, real t, quaternionf *result)
{
#include IN(between)
}
BLOCK void load_first(void const *a, quaternionf *transform)
{
#include IN(load_first)
}
BLOCK void load_node(void const *a, quaternionf *result)
{
#include IN(load_node)
}
BLOCK void load_macro(void const *a, quaternionf *result)
{
	QUANTIZED_ROTATION_LOAD(a, result);
}
BLOCK void blend_macro(void const *a, void const *b, real t0, real t1, quaternionf *result)
{
	QUANTIZED_ROTATION_BLEND(a, b, t0, t1, result);
}
BLOCK void shorter(quaternionf *destination, quaternionf const *source, real fraction)
{
#include IN(shorter)
}
BLOCK void multiply(quaternionf const *a, quaternionf const *b, quaternionf *result)
{
	__attribute__((aligned(16))) dword sign[4] = {0, 0, 0, 0x80000000};
#include IN(multiply)
}

/* the same few instructions in other functions, which name other variables */
BLOCK long floor_016ae0(real value)
{
#include IN(floor_016ae0)
}
BLOCK long floor_texture(real value)
{
#include IN(floor_texture)
}
BLOCK long floor_180b60(real value)
{
#include IN(floor_180b60)
}
BLOCK real inverse_sqrt_02b400(real magnitude)
{
	real result;
#include IN(inverse_sqrt_02b400)
	return result;
}
BLOCK real inverse_sqrt_249170(real squared)
{
	real inverse;
#include IN(inverse_sqrt_249170)
	return inverse;
}
BLOCK real inverse_sqrt_13b390(real denominator)
{
	real reciprocal;
#include IN(inverse_sqrt_13b390)
	return reciprocal;
}
