/* port/compat/x86_in_c.h: what the game's assembly blocks do, in plain C++.

   The game's source holds some 130 blocks of x86 assembly: rounding on the
   x87 unit, bit scans, the time stamp counter, and vector arithmetic in MMX
   and SSE registers. The console and the PC run those blocks as they are. A
   processor that is not an x86 cannot, so there the game's source calls the
   functions below in their place. Each gives the block's own answer, bit for
   bit, for every operand the block can meet, and x86_in_c_test.py runs each
   beside the assembly it stands for.

   Where the answers could differ, and what is done about it:
   - x86's conversions of a number that is too large for the integer, or of
     something that is not a number, give 0x80000000. ARM's give the nearest
     integer that fits, or 0.
   - rcpss and rsqrtss give a table's answer, 12 bits of it: reciprocal.h's,
     which is that of Intel's processors, the console's maker's.
   - The sums are added in the block's order, one rounding each. The build must
     not join a product and a sum in one instruction (-ffp-contract=off).

   One difference stays: an operation without a result, such as infinity less
   infinity, gives a "not a number" whose sign is set on x86 and clear on ARM.

   msvc.h includes it for a build that cannot read the blocks: one for another
   processor, or one by GCC. */

#ifndef PORT_X86_IN_C_H
#define PORT_X86_IN_C_H

#include "reciprocal.h"

#define X86_BODY static inline

/* a float's bits, and the float with given bits */
X86_BODY unsigned long x86_bits(float value)
{
	union { float f; unsigned int u; } both;
	both.f = value;
	return both.u;
}
X86_BODY float x86_float(unsigned int bits)
{
	union { float f; unsigned int u; } both;
	both.u = bits;
	return both.f;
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
X86_BODY void x87_fistp(long *result, double value) { *result = x87_rounded(value); }
X86_BODY void x87_fistp(unsigned long *result, double value) { *result = (unsigned long)x87_rounded(value); }
X86_BODY void x87_fistp(int *result, double value) { *result = (int)x87_rounded(value); }
X86_BODY void x87_fistp(unsigned int *result, double value) { *result = (unsigned int)x87_rounded(value); }
X86_BODY void x87_fistp(volatile long *result, double value) { *result = x87_rounded(value); }
/* one block (0x2760a0) puts the integer in a float's place, bits and all */
X86_BODY void x87_fistp(float *result, double value) { *result = x86_float((unsigned int)x87_rounded(value)); }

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

/* bsf and bsr: the lowest and the highest set bit. Of no bits at all they
   leave the register as it was, which is the second argument */
X86_BODY long x86_bsf(unsigned long mask, long before)
{
	return mask ? (long)__builtin_ctz((unsigned int)mask) : before;
}
X86_BODY long x86_bsr(unsigned long mask, long before)
{
	return mask ? 31 - (long)__builtin_clz((unsigned int)mask) : before;
}

/* ---- the time stamp counter ---- */

/* rdtsc, at the console's rate, as behind the instruction itself (msvc.h) */
#ifndef PORT_C_LABEL /* msvc.h's; a test has this header alone */
#define PORT_C_LABEL(name) __asm__(name)
#endif
extern "C" unsigned long long __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
X86_BODY __int64 x86_rdtsc(void) { return (__int64)port_time_stamp(); }

/* ---- roots and reciprocals ---- */

/* sqrtss */
X86_BODY float x86_sqrtss(float value)
{
	return value < 0.0f ? x86_float(0xffc00000u) : __builtin_sqrtf(value);
}

/* rcpss and rsqrtss: the approximate reciprocal of a number and of its root */
X86_BODY float x86_rcpss(float value) { return port_reciprocal(value); }
X86_BODY float x86_rsqrtss(float value) { return port_reciprocal_root(value); }

/* ---- colours: floats from 0 to 1 packed in four bytes ---- */

/* four rounded numbers, blue lowest, each shifted to its place: the first form
   keeps what a number above 255 has in the next one's bits, as its block does */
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

/* pmulhw and its neighbours: from the first colour towards the second by t of
   16384, each of the four bytes in 16-bit steps, which wrap around */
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

/* the exclusive-or of the buffer's 8-byte words from the last to the first,
   from a seed where their number is odd, its halves joined */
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
X86_BODY float x86_dot9(float const *a, float const *b)
{
	float sum[4];
	for (int i = 0; i < 4; i++)
		sum[i] = a[i] * b[i] + a[i + 4] * b[i + 4];
	const float even = sum[0] + sum[2], odd = sum[1] + sum[3];
	return odd + (a[8] * b[8] + even);
}

/* the squared distance between two points */
X86_BODY float x86_distance_squared(float const *a, float const *b)
{
	const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return x * x + y * y + z * z;
}

/* a matrix here is a scale, three rows of three numbers and a place */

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

/* the squared length, in the two orders the blocks add in, times the estimate
   of its root: with rsqrtps each of the four has a sum of its own, whose order
   differs, and with rsqrtss all four share the first */
X86_BODY void x86_normalize4(float *q)
{
	const float ii = q[0] * q[0], jj = q[1] * q[1], kk = q[2] * q[2], ww = q[3] * q[3];
	/* lanes 0 and 2 hold ii + kk, lanes 1 and 3 jj + ww, and each adds the
	   other pair to its own; addition gives the same sum either way round */
	const float scale = x86_rsqrtss((ii + kk) + (jj + ww));
	for (int i = 0; i < 4; i++)
		q[i] *= scale;
}

/* four 16-bit numbers as a rotation of length one */
X86_BODY void x86_rotation_load(void const *quantized, float *result)
{
	short part[4];
	float q[4];
	__builtin_memcpy(part, quantized, 8);
	for (int i = 0; i < 4; i++)
		q[i] = (float)part[i];
	x86_normalize4(q);
	for (int i = 0; i < 4; i++)
		result[i] = q[i];
}

/* t0 of the one and t1 of the other, as a rotation of length one */
X86_BODY void x86_rotation_blend(void const *a, void const *b, float t0, float t1, float *result)
{
	short part_a[4], part_b[4];
	float q[4];
	__builtin_memcpy(part_a, a, 8);
	__builtin_memcpy(part_b, b, 8);
	for (int i = 0; i < 4; i++)
		q[i] = (float)part_a[i] * t0 + (float)part_b[i] * t1;
	x86_normalize4(q);
	for (int i = 0; i < 4; i++)
		result[i] = q[i];
}

/* from a towards b by t, as a rotation of length one */
X86_BODY void x86_rotation_between(float const *a, float const *b, float t, float *result)
{
	float q[4];
	for (int i = 0; i < 4; i++)
		q[i] = (b[i] - a[i]) * t + a[i];
	x86_normalize4(q);
	for (int i = 0; i < 4; i++)
		result[i] = q[i];
}

/* the same with the shorter way round chosen: the source's signs are turned
   where the two point away from each other */
X86_BODY void x86_rotation_blend_shorter(float *destination, float const *source, float fraction)
{
	const float dot = (destination[0] * source[0] + destination[2] * source[2]) +
		(destination[1] * source[1] + destination[3] * source[3]);
	/* (a sum without a result has its sign set on x86 alone, and the block goes by it) */
	const unsigned int sign = dot != dot ? 0x80000000u : (unsigned int)x86_bits(dot) & 0x80000000u;
	float q[4];
	for (int i = 0; i < 4; i++)
		q[i] = (x86_float((unsigned int)x86_bits(source[i]) ^ sign) - destination[i]) * fraction + destination[i];
	x86_normalize4(q);
	for (int i = 0; i < 4; i++)
		destination[i] = q[i];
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

/* a rotation, a place and a scale, eight numbers, as a matrix (0x1421f0). A
   rotation of almost no length gives the unit rows */
X86_BODY void x86_orientation_to_matrix(float const *rotation, float epsilon, float one, float *matrix)
{
	float *const rows = matrix + 1;
	const float ii = rotation[0] * rotation[0], jj = rotation[1] * rotation[1];
	const float kk = rotation[2] * rotation[2], ww = rotation[3] * rotation[3];
	const float length = (ii + kk) + (jj + ww);
	if (!(length > epsilon))
	{
		for (int i = 0; i < 9; i++)
			rows[i] = i % 4 ? 0.0f : one;
	}
	else
	{
		/* twice the reciprocal: the estimate, made better by one step */
		float two = x86_rcpss(length);
		const float correction = length * two * two;
		two = two + two;
		two = two - correction;
		two = two + two;
		float q[4], x[4], y[4], w[4];
		for (int i = 0; i < 4; i++)
			q[i] = rotation[i] * two;
		for (int i = 0; i < 4; i++)
		{
			x[i] = rotation[0] * q[i];
			w[i] = rotation[3] * q[i];
			y[i] = rotation[1] * q[i];
		}
		const float zz = q[2] * rotation[2];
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
	matrix[0] = rotation[7];
	for (int i = 0; i < 3; i++)
		matrix[10 + i] = rotation[4 + i];
}

#endif /* PORT_X86_IN_C_H */
