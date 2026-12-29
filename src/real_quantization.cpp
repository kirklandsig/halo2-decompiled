// @flags /O2 /Gr /arch:SSE
/* Turns numbers in a known range into small integers and back. */

#include "base_definitions.h"
#include "x87_round.h"
#include "real_quantization.h"
#include "real_math_types.h"

#define k_byte_quantization_minimum_range 0.0001f

// Encodes a number as a byte. For values in range, rounding down keeps the decoded value
// at or below the input. Ranges no wider than 0.0001 encode as zero.
// @retail 0x11f470
byte real_pack_byte_rounded_down(real lo, real hi, real value)
{
	real range = hi - lo;
	byte result = 0;

	if (range > k_byte_quantization_minimum_range)
	{
		result = (byte)((value - lo) / range * 255.f);
		while (result > 0)
		{
			real decoded;
			if (result == 255)
			{
				decoded = hi;
			}
			else
			{
				decoded = range * ((real)result * (1.f / 255.f)) + lo;
			}
			if (!(decoded > value))
			{
				break;
			}
			result--;
		}
		return result;
	}
	return 0;
}

// Turns three numbers into three integer codes of the given width in bits. Each number is clamped to its own
// range. The function divides the range into 2^bits - 1 steps and counts steps from the low bound.
// The processor's current rounding mode picks the integer code. The width of a step is rounded too, so
// even the high bound can give a code other than 2^bits - 1.
// @retail 0x11f4f0
void real3_quantize_in_bounds(
	real const *in,
	real_bounds const *ranges,
	long bits,
	long *out)
{
	long i = 0;

	do
	{
		real value;
		real lo;
		real hi;

		if (ranges[i].lo > in[i])
		{
			value = ranges[i].lo;
		}
		else if (in[i] > ranges[i].hi)
		{
			value = ranges[i].hi;
		}
		else
		{
			value = in[i];
		}
		lo = ranges[i].lo;
		hi = ranges[i].hi;
		value = (value - lo) / ((hi - lo) / (real)((1 << bits) - 1));
		out[i] = real_to_long(value);
		i++;
	}
	while (i < 3);
}

// Decodes three integer codes into three real numbers, each with its own pair of bounds.
// Zero gives the low bound exactly. The largest code of the given bit width and any larger
// code give the high bound exactly.
// @retail 0x11f580
void real3_dequantize_in_bounds(
	real_bounds const *ranges,
	long bits,
	real *out,
	long const *in)
{
	long i = 0;
	long maximum_code = (1 << bits) - 1;

	do
	{
		long code = in[i];
		real hi = ranges[i].hi;
		real lo = ranges[i].lo;
		real value;

		if (code == 0)
		{
			value = lo;
		}
		else if (code >= maximum_code)
		{
			value = hi;
		}
		else
		{
			value = ((real)(maximum_code - code) * lo + (real)code * hi) / (real)maximum_code;
		}
		out[i] = value;
		i++;
	}
	while (i < 3);
}
