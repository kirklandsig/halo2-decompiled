/* Replace the game's x86 assembly blocks with portable C++.
   Start with not_x86/source.py to find the function for a block.
   For integer rounding and color packing, start with x87_rounded below.

   Keep the original order and round each operation separately
   (-ffp-contract=off). ARM can give an invalid result a different NaN
   sign, so handle the sign explicitly where the game tests it. */

#ifndef PORT_X86_IN_C_H
#define PORT_X86_IN_C_H

#ifdef PORT_CONSOLE_FLOATS
#pragma clang fp contract(off)
#endif

#include "reciprocal.h"

#define X86_BODY static inline

/* x86_bits returns the bit pattern of a float. x86_float turns the bits back into a float.
   Keep the unsigned long result that the game and test callers expect from x86_bits. */
X86_BODY unsigned long x86_bits(float value) { return port_reciprocal_bits(value); }
X86_BODY float x86_float(unsigned int bits) { return port_reciprocal_real(bits); }

/* Returns a float variable as it stands in memory, rounded. An assembly block reads its
   variables there, where the console's compiler has stored them. The empty __asm__ names
   the variable's place in memory, so the compiler reads it from there and does not use the
   unrounded value that the float unit had before the store (not_x86/console_floats.py). */
X86_BODY float x86_read(float const &variable)
{
	__asm__("" : : "m"(variable));
	return variable;
}

/* ---- numbers to integers ---- */

/* fld, fistp: to the nearest integer, and to the even one of two that are as
   near; 0x80000000 for what does not fit. Adding 1.5 * 2^52 to a double leaves
   no bits for a fraction, so the sum's low 32 bits are the rounded number. The
   value of a float, and the product of two, is exact in a double. */
X86_BODY long x87_rounded(double value)
{
	union { double d; unsigned int u[2]; } sum;
	if (!(value >= -2147483648.5 && value < 2147483647.5))
		return (long)0x80000000;
	sum.d = value + 6755399441055744.0;
	return (long)sum.u[0];
}
X86_BODY void x87_fistp(long *result, float value) { *result = x87_rounded(value); }
X86_BODY void x87_fistp(unsigned long *result, float value) { *result = (unsigned long)x87_rounded(value); }
X86_BODY void x87_fistp(int *result, float value) { *result = (int)x87_rounded(value); }
X86_BODY void x87_fistp(unsigned int *result, float value) { *result = (unsigned int)x87_rounded(value); }
X86_BODY void x87_fistp(volatile long *result, float value) { *result = x87_rounded(value); }
/* one block (ai_play_sound_and_wait) puts the integer in a float's place, bits and all */
X86_BODY void x87_fistp(float *result, float value) { *result = x86_float((unsigned int)x87_rounded(value)); }

/* cvttss2si: the fraction cut off; 0x80000000 for what does not fit */
X86_BODY long x86_cvttss2si(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (long)value : (long)0x80000000;
}

/* the game's floor: the fraction cut off, less one where that rounded up */
X86_BODY long x86_floor(float value, float zero)
{
	long whole = x86_cvttss2si(value);
	if (value < zero && (float)whole != value)
		whole = (long)((unsigned long)whole - 1);
	return whole;
}

/* ---- bits ---- */

/* bsf and bsr: the lowest and the highest set bit. For a zero mask,
   these functions return the second argument. */
X86_BODY long x86_bsf(unsigned long mask, long before)
{
	return mask ? (long)__builtin_ctz((unsigned int)mask) : before;
}
X86_BODY long x86_bsr(unsigned long mask, long before)
{
	return mask ? 31 - (long)__builtin_clz((unsigned int)mask) : before;
}

/* ---- the time stamp counter ---- */

/* Read the clock at the console's rate, as the call after rdtsc does in msvc.h. */
#ifndef PORT_C_LABEL /* msvc.h's; a test has this header alone */
#define PORT_C_LABEL(name) __asm__(name)
#endif
extern "C" unsigned long long __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
X86_BODY __int64 x86_rdtsc(void) { return (__int64)port_time_stamp(); }

/* ---- roots and reciprocals ---- */

/* Compute the single-precision square root as sqrtss does. Set the NaN sign for negative inputs.
   The unsigned subtraction tests for bit patterns from 0x80000001 through 0xff800000.
   These include negative infinity and exclude negative zero and NaNs.
   A single instruction avoids a library call or a choice between floats that not_x86/console_floats.py
   would mistake for one of the game's. */
X86_BODY float x86_sqrtss(float value)
{
	const unsigned int below_zero = (unsigned int)x86_bits(value) - 0x80000001u < 0x7f800000u;
#ifdef __clang__
	const float root = __builtin_elementwise_sqrt(value);
#else
	const float root = __builtin_sqrtf(value);
#endif
	return x86_float((unsigned int)x86_bits(root) | below_zero << 31);
}

/* rcpss and rsqrtss: the approximate reciprocal of a number and of its root */
X86_BODY void x86_rcpss(float *result, float value) { *result = port_reciprocal(value); }
X86_BODY void x86_rsqrtss(float *result, float value) { *result = port_reciprocal_root(value); }

/* ---- colors: floats from 0 to 1 packed in four bytes ---- */

/* Pack alpha, red, green and blue from color in that order, with blue in the low byte.
   Multiply each component by scale and round it. Like the assembly block, x86_pack_color4f
   lets excess bits spill into higher bytes. Bits above the alpha byte fall outside the result.
   x86_pack_color3f keeps only the low 8 bits of each red, green and blue component.
   x86_pack_alpha returns the alpha byte in the high byte position. */
X86_BODY unsigned long x86_pack_color4f(float const *color, float scale)
{
	const unsigned long alpha = (unsigned long)x87_rounded((double)color[0] * scale);
	const unsigned long red = (unsigned long)x87_rounded((double)color[1] * scale);
	const unsigned long green = (unsigned long)x87_rounded((double)color[2] * scale);
	const unsigned long blue = (unsigned long)x87_rounded((double)color[3] * scale);
	return blue | green << 8 | red << 16 | alpha << 24;
}
X86_BODY unsigned long x86_pack_color3f(float const *color, float scale)
{
	const unsigned long red = (unsigned long)x87_rounded((double)color[0] * scale) & 0xff;
	const unsigned long green = (unsigned long)x87_rounded((double)color[1] * scale) & 0xff;
	const unsigned long blue = (unsigned long)x87_rounded((double)color[2] * scale) & 0xff;
	return blue | green << 8 | red << 16;
}
X86_BODY unsigned long x86_pack_alpha(float alpha, float scale)
{
	return (unsigned long)x87_rounded((double)alpha * scale) << 24;
}

/* Blends two packed colors, byte by byte, from first toward second by the fraction t.
   whole is 1.0 as the block counts it, 16384. Each byte is worked out in 16 bits. Like pmulhw,
   the multiplication keeps the high 16 bits of the product. They still hold one bit of
   fraction, which adding one and shifting right rounds away. */
X86_BODY unsigned long x86_pixel32_interpolate(float t, unsigned long second, unsigned long first, float whole)
{
	const short part = (short)x87_rounded((double)(t * whole));
	unsigned long pixel = 0;
	for (int i = 0; i < 32; i += 8)
	{
		const short from = (short)(first >> i & 0xff), to = (short)(second >> i & 0xff);
		short step = (short)((unsigned short)(short)(to - from) << 3);
		step = (short)((int)step * part >> 16);
		step = (short)((short)(step + 1) >> 1);
		const short sum = (short)(from + step);
		pixel |= (unsigned long)(sum < 0 ? 0 : sum > 255 ? 255 : sum) << i;
	}
	return pixel;
}

/* ---- a buffer's checksum ---- */

/* Computes the buffer's checksum by XORing the halves of every complete eight-byte word.
   The seed contributes only when the number of words is odd. */
X86_BODY unsigned long x86_checksum(void const *buffer, unsigned long size)
{
	const unsigned long words = size >> 3;
	unsigned int low = words & 1 ? 0x08040201u : 0, high = words & 1 ? 0x80402010u : 0;
	const unsigned char *at = (const unsigned char *)buffer;
	for (unsigned long i = 0; i < words; i++, at += 8)
	{
		unsigned int word[2];
		__builtin_memcpy(word, at, 8);
		low ^= word[0];
		high ^= word[1];
	}
	return low ^ high;
}

/* ---- vectors ---- */

/* two blocks of nine numbers: the sum of their products. The block adds the
   products in two groups of four, those in pairs, and the ninth in between. */
X86_BODY void x86_dot9(float *result, float const *a, float const *b)
{
	float sum[4];
	for (int i = 0; i < 4; i++)
		sum[i] = a[i] * b[i] + a[i + 4] * b[i + 4];
	const float even = sum[0] + sum[2], odd = sum[1] + sum[3];
	*result = odd + (a[8] * b[8] + even);
}

/* the squared distance between two points */
X86_BODY void x86_distance_squared(float *result, float const *a, float const *b)
{
	const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	*result = x * x + y * y + z * z;
}

/* Matrix layout in floats, with scale at 0, three rows at 1..9
   and translation at 10..12. */

/* points through a matrix, the rows times the scale first */
X86_BODY void x86_transform_points(float const *matrix, long count, float const *source, float *destination)
{
	float row[3][3];
	for (int i = 0; i < 9; i++)
		row[i / 3][i % 3] = matrix[1 + i] * matrix[0];
	for (; count > 0; count--, source += 3, destination += 3)
	{
		const float x = source[0], y = source[1], z = source[2];
		for (int i = 0; i < 3; i++)
			destination[i] = (x * row[0][i] + y * row[1][i]) + (z * row[2][i] + matrix[10 + i]);
	}
}

/* the product of two matrices. The result may be one of the two: each part is
   written where the block writes it, after the parts it is made of are read */
X86_BODY void x86_transform_product(float const *a, float const *b, float *result)
{
	float const scale = a[0];
	float const result_scale = b[0] * scale;
	float row[3][3];
	for (int i = 0; i < 9; i++)
		row[i / 3][i % 3] = a[1 + i];
	{
		const float x = b[10], y = b[11], z = b[12];
		float place[3];
		for (int i = 0; i < 3; i++)
			place[i] = ((x * row[0][i] + y * row[1][i]) + z * row[2][i]) * scale + a[10 + i];
		for (int i = 0; i < 3; i++)
			result[10 + i] = place[i];
	}
	for (int j = 2; j >= 0; j--)
	{
		const float x = b[1 + j * 3], y = b[2 + j * 3], z = b[3 + j * 3];
		for (int i = 0; i < 3; i++)
			result[1 + j * 3 + i] = x * row[0][i] + (y * row[1][i] + z * row[2][i]);
	}
	result[0] = result_scale;
}

/* ---- rotations: four numbers, i j k w ---- */

/* Return the rotation's squared length, pairing i with k and j with w to preserve the assembly's rounding. */
X86_BODY __attribute__((always_inline)) float x86_squared_length4(float const *q)
{
	const float ii = q[0] * q[0], jj = q[1] * q[1], kk = q[2] * q[2], ww = q[3] * q[3];
	return (ii + kk) + (jj + ww);
}

/* Scale the rotation to approximately unit length using the reciprocal square root. */
X86_BODY void x86_normalize4(float const *q, float *result)
{
	const float scale = port_reciprocal_root(x86_squared_length4(q));
	for (int i = 0; i < 4; i++)
		result[i] = q[i] * scale;
}

/* Converts four 16-bit numbers to a rotation of approximately unit length.
   Four zeros give four NaNs. */
X86_BODY void x86_rotation_load(void const *quantized, float *result)
{
	short part[4];
	float q[4];
	__builtin_memcpy(part, quantized, 8);
	for (int i = 0; i < 4; i++)
		q[i] = (float)part[i];
	x86_normalize4(q, result);
}

/* Adds t0 times the rotation a and t1 times the rotation b, each packed as four 16-bit numbers.
   The result is a rotation of approximately unit length. A zero sum gives four NaNs. */
X86_BODY void x86_rotation_blend(void const *a, void const *b, float t0, float t1, float *result)
{
	short part_a[4], part_b[4];
	float q[4];
	__builtin_memcpy(part_a, a, 8);
	__builtin_memcpy(part_b, b, 8);
	for (int i = 0; i < 4; i++)
		q[i] = (float)part_a[i] * t0 + (float)part_b[i] * t1;
	x86_normalize4(q, result);
}

/* Blends from a toward b by t and normalizes the rotation to approximately unit length.
   A zero blend gives four NaNs. */
X86_BODY void x86_rotation_between(float const *a, float const *b, float t, float *result)
{
	float q[4];
	for (int i = 0; i < 4; i++)
		q[i] = (b[i] - a[i]) * t + a[i];
	x86_normalize4(q, result);
}

/* Blends destination toward source by fraction and writes the result back to destination, as a
   rotation of approximately unit length. It takes the shorter way round: the source's signs are
   turned where the two point away from each other. */
X86_BODY void x86_rotation_blend_shorter(float *destination, float const *source, float fraction)
{
	const float dot = (destination[0] * source[0] + destination[2] * source[2]) +
		(destination[1] * source[1] + destination[3] * source[3]);
	/* The block uses the sign bit. An invalid x86 sum gives a negative NaN. */
	const unsigned int sign = dot != dot ? 0x80000000u : (unsigned int)x86_bits(dot) & 0x80000000u;
	float q[4];
	for (int i = 0; i < 4; i++)
		q[i] = (x86_float((unsigned int)x86_bits(source[i]) ^ sign) - destination[i]) * fraction + destination[i];
	x86_normalize4(q, destination);
}

/* the product of two rotations */
X86_BODY void x86_rotation_product(float const *a, float const *b, float *result)
{
	const float ai = a[0], aj = a[1], ak = a[2], aw = a[3];
	const float bi = b[0], bj = b[1], bk = b[2], bw = b[3];
	result[0] = ((aw * bi + bw * ai) + bk * aj) - ak * bj;
	result[1] = ((aw * bj + bw * aj) + bi * ak) - ai * bk;
	result[2] = ((aw * bk + bw * ak) + bj * ai) - aj * bi;
	result[3] = ((aw * bw + -(bi * ai)) + -(bj * aj)) - ak * bk;
}

/* a rotation, a place and a scale, eight numbers, as a matrix (matrix4x3_from_rigid_transform). A
   rotation of almost no length gives the unit rows */
X86_BODY void x86_orientation_to_matrix(float const *orientation, float epsilon, float one, float *matrix)
{
	float *const rows = matrix + 1;
	const float length_squared = x86_squared_length4(orientation);
	if (!(length_squared > epsilon))
	{
		for (int i = 0; i < 9; i++)
			rows[i] = i % 4 ? 0.0f : one;
	}
	else
	{
		/* Refine the reciprocal once, then double it for the matrix. */
		float factor = port_reciprocal(length_squared);
		const float correction = length_squared * factor * factor;
		factor = factor + factor;
		factor = factor - correction;
		factor = factor + factor;
		float q[4], x[4], y[4], w[4];
		for (int i = 0; i < 4; i++)
			q[i] = orientation[i] * factor;
		for (int i = 0; i < 4; i++)
		{
			x[i] = orientation[0] * q[i];
			w[i] = orientation[3] * q[i];
			y[i] = orientation[1] * q[i];
		}
		const float zz = q[2] * orientation[2];
		/* xy, xz and yz with the products of w added or taken away */
		rows[1] = x[1] + w[2];
		rows[2] = x[2] + -w[1];
		rows[3] = x[1] + -w[2];
		rows[6] = x[2] + w[1];
		rows[0] = (one - zz) - y[1];
		rows[4] = (one - zz) - x[0];
		rows[8] = (one - x[0]) - y[1];
		rows[7] = y[2] - w[0];
		rows[5] = y[2] + w[0];
	}
	matrix[0] = orientation[7];
	for (int i = 0; i < 3; i++)
		matrix[10 + i] = orientation[4 + i];
}

#ifdef PORT_CONSOLE_FLOATS
#pragma clang fp contract(fast)
#endif

#endif /* PORT_X86_IN_C_H */
