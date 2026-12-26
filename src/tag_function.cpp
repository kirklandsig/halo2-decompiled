// @flags /O2 /arch:SSE /Gr
/* Tag functions: curves in the tags that turn an input into a number or a color. A function is a block of
   bytes: a header (s_function_header), then the parameters of its type, once for each range. A function has
   one range, or two that the caller blends between. */

#include "base_definitions.h"
#include "x87_round.h"
#include "real_math_types.h"
#include "globals.h"
#include <xmmintrin.h>
#include "tag_function.h"
#include "curve_tables.h"
#include "shader_pass_parameters.h"
#include "color_conversion.h"

/* A block of bytes in a tag: its size and its address. */
struct s_tag_data
{
	long size;
	byte *address;
};

enum
{
	_function_identity = 0,
	_function_constant,
	_function_transition,
	_function_periodic,
	_function_linear,
	_function_linear_key,
	_function_multi_linear_key,
	_function_spline,
	_function_multi_spline,
	_function_exponent,
	_function_spline2,
	k_number_of_function_types
};

/* The flags of a function: whether it has two ranges, and in the high four bits the kind of its output. */
enum
{
	_function_has_two_ranges_flag = 0x1,
	k_function_output_shift = 4,
	k_function_output_mask = 0xf0
};

/* The kinds of output: a scalar within the bounds, or one to four colors. */
enum
{
	_function_output_scalar = 0,
	_function_output_color_constant,
	_function_output_color_2,
	_function_output_color_3,
	_function_output_color_4
};

/* Exponents, inputs and lengths of splines below this count as zero. */
#define k_function_epsilon 0.0001f

/* The start of a function's data. function_type holds the transition or periodic curve of each range. */
struct s_function_header
{
	byte type;
	byte flags;
	byte function_type[2];
	union
	{
		real_bounds bounds;
		dword colors[4];
	};
};

/* A spline with its first range: the four control points, then the coefficients of the cubic, highest power
   first. */
struct s_function_spline
{
	s_function_header header;
	point2f points[4];
	real coefficients[4];
};

/* The number of real parameters that each function type has per range. */
extern byte const g_tag_function_parameter_count_table[k_number_of_function_types] = { 0, 1, 2, 4, 6, 20, 32, 12, 4, 3, 12 };

/* Approximates sqrt(a) / sqrt(b): halves the exponent of a in its bits, and multiplies by the processor's
   estimate of 1 / sqrt(b). */
static __forceinline real square_root_ratio_approximate(real a, real b)
{
	real root;
	*(long *)&root = (*(long *)&a >> 1) + 0x1fc00000;
	real denominator = b;
	real reciprocal;

	__asm
	{
#if GAME_BUILD && defined(PORT_RSQRTSS_XMM0_FROM) /* the PC version's own routine for this instruction */
		PORT_RSQRTSS_XMM0_FROM(denominator)
#else
		rsqrtss xmm0, denominator
#endif
		movss reciprocal, xmm0
	}
	return root * reciprocal;
}

static inline real length_squared_components(real a, real b)
{
	return a * a + b * b;
}

static inline real interpolate_linear(real a, real b, real t)
{
	return (1.0f - t) * a + b * t;
}

// Finds a control point of one range of a function whose parameters start with points: the linear types and
// the splines. Returns NULL for other types.
// @retail 0x13bec0
point2f *tag_function_get_control_point(s_tag_data const *function, byte range_index, byte point_index)
{
	byte type = ((s_function_header *)function->address)->type;
	if (type >= _function_linear && (type <= _function_multi_spline || type == _function_spline2))
	{
		s_function_header *header = (s_function_header *)function->address;
		return (point2f *)((real *)(header + 1) + g_tag_function_parameter_count_table[header->type] * range_index + point_index * 2);
	}
	return NULL;
}

// Evaluates a function at an input and limits the result to 0 to 1. range, from 0 to 1, blends between the
// two ranges, if the function has them. A constant function gives range itself, or 0 without two ranges.
// The two multi types, and a function without data, give 0.
// @retail 0x13b390
real tag_function_evaluate_fraction(void const *function, real input, real range)
{
	s_tag_data const *tag_data = (s_tag_data const *)function;
	real result = 0.0f;

	if (tag_data->address && tag_data->size > 0)
	{
		s_function_header const *header = (s_function_header const *)tag_data->address;
		real const *parameters = (real const *)(header + 1);

		switch (header->type)
		{
		case _function_identity:
			result = input;
			break;
		case _function_constant:
			if (header->flags & _function_has_two_ranges_flag)
			{
				result = range;
			}
			else
			{
				result = 0.0f;
			}
			break;
		case _function_transition:
		{
			real x = curve_evaluate_transition(input, header->function_type[0]);
			result = (parameters[1] - parameters[0]) * x + parameters[0];
			if (header->flags & _function_has_two_ranges_flag)
			{
				parameters += 2;
				x = curve_evaluate_transition(input, header->function_type[1]);
				real high = (parameters[1] - parameters[0]) * x + parameters[0];
				result = interpolate_linear(result, high, range);
			}
			break;
		}
		case _function_exponent:
		{
			// An exponent near 0 gives 1, whatever the two end values are. So does an input near 0 with a
			// negative exponent.
			real exponent = parameters[2];
			if (fabs(exponent) < k_function_epsilon || (0.0f > exponent && fabs(input) < k_function_epsilon))
			{
				result = 1.0f;
			}
			else
			{
				result = (real)((parameters[1] - parameters[0]) * pow(input, exponent) + parameters[0]);
			}
			if (header->flags & _function_has_two_ranges_flag)
			{
				parameters += 3;
				real high;
				exponent = parameters[2];
				if (fabs(exponent) < k_function_epsilon || (0.0f > exponent && fabs(input) < k_function_epsilon))
				{
					high = 1.0f;
				}
				else
				{
					high = (real)((parameters[1] - parameters[0]) * pow(input, exponent) + parameters[0]);
				}
				result = interpolate_linear(result, high, range);
			}
			break;
		}
		case _function_periodic:
		{
			real x = curve_evaluate_periodic(header->function_type[0], parameters[0] * input + parameters[1]);
			result = (parameters[3] - parameters[2]) * x + parameters[2];
			if (header->flags & _function_has_two_ranges_flag)
			{
				parameters += 4;
				x = curve_evaluate_periodic(header->function_type[1], parameters[0] * input + parameters[1]);
				real high = (parameters[3] - parameters[2]) * x + parameters[2];
				result = interpolate_linear(result, high, range);
			}
			break;
		}
		case _function_linear:
			// The parameters after the two points are the slope and the offset.
			result = parameters[4] * input + parameters[5];
			if (header->flags & _function_has_two_ranges_flag)
			{
				parameters += 6;
				result = interpolate_linear(result, parameters[4] * input + parameters[5], range);
			}
			break;
		case _function_linear_key:
		{
			// After the four points come the start of each segment, the inverse of its length and its height.
			// The result is the first height plus those of the other three as far as the input has passed
			// them.
			real value;
			value = (input - parameters[9]) * parameters[13];
			real t0 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
			value = (input - parameters[10]) * parameters[14];
			real t1 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
			value = (input - parameters[11]) * parameters[15];
			real t2 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
			result = parameters[19] * t2 + parameters[18] * t1 + parameters[17] * t0 + parameters[16];
			if (header->flags & _function_has_two_ranges_flag)
			{
				parameters += 20;
				value = (input - parameters[9]) * parameters[13];
				t0 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
				value = (input - parameters[10]) * parameters[14];
				t1 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
				value = (input - parameters[11]) * parameters[15];
				t2 = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
				real high = parameters[19] * t2 + parameters[18] * t1 + parameters[17] * t0 + parameters[16];
				result = interpolate_linear(result, high, range);
			}
			break;
		}
		case _function_spline:
		case _function_spline2:
		{
			// The second kind of spline first bends the input: the ratio of the lengths of its first and last
			// control segments is the exponent. A tiny last segment leaves t alone. Otherwise a tiny first
			// segment gives 1 and nearly equal squared lengths leave t alone.
			real t = input;
			if (header->type == _function_spline2)
			{
				point2f const *p0 = tag_function_get_control_point(tag_data, 0, 0);
				point2f const *p1 = tag_function_get_control_point(tag_data, 0, 1);
				point2f const *p2 = tag_function_get_control_point(tag_data, 0, 2);
				point2f const *p3 = tag_function_get_control_point(tag_data, 0, 3);
				real end_length_squared = length_squared_components(p2->x - p3->x, p2->y - p3->y);
				if (end_length_squared > k_function_epsilon)
				{
					real start_length_squared = length_squared_components(p0->x - p1->x, p0->y - p1->y);
					if (fabs(start_length_squared) < k_function_epsilon)
					{
						t = 1.0f;
					}
					else if (!(fabs(start_length_squared - end_length_squared) < k_function_epsilon))
					{
						// The reference is there to match the original's code.
						real const &ratio = square_root_ratio_approximate(start_length_squared, end_length_squared);
						real value = (real)pow(input, ratio);
						t = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
					}
				}
			}
			real const *coefficients = ((s_function_spline const *)header)->coefficients;
			real t2 = t * t;
			real t3 = t2 * t;
			result = coefficients[1] * t2 + coefficients[2] * t + coefficients[0] * t3 + coefficients[3];
			if (header->flags & _function_has_two_ranges_flag)
			{
				coefficients += 12;
				// The second range inherits the first range's t unless it computes a new one.
				if (header->type == _function_spline2)
				{
					point2f const *p0 = tag_function_get_control_point(tag_data, 1, 0);
					point2f const *p1 = tag_function_get_control_point(tag_data, 1, 1);
					point2f const *p2 = tag_function_get_control_point(tag_data, 1, 2);
					point2f const *p3 = tag_function_get_control_point(tag_data, 1, 3);
					real end_length_squared = length_squared_components(p2->x - p3->x, p2->y - p3->y);
					if (end_length_squared > k_function_epsilon)
					{
						real start_length_squared = length_squared_components(p0->x - p1->x, p0->y - p1->y);
						if (fabs(start_length_squared) < k_function_epsilon)
						{
							t = 1.0f;
						}
						else if (!(fabs(start_length_squared - end_length_squared) < k_function_epsilon))
						{
							real const &ratio = square_root_ratio_approximate(start_length_squared, end_length_squared);
							real value = (real)pow(input, ratio);
							t = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
						}
					}
					t2 = t * t;
					t3 = t2 * t;
				}
				real high = coefficients[1] * t2 + coefficients[2] * t + coefficients[0] * t3 + coefficients[3];
				result = interpolate_linear(result, high, range);
			}
			break;
		}
		default:
			goto done;
		}
	}

done:
	return 0.0f > result ? 0.0f : (result > 1.0f ? 1.0f : result);
}

// Maps a value from 0 to 1 to the output bounds of the function. If the output is a color, the value is
// returned as it is.
// @retail 0x13bb40
real tag_function_scale_to_bounds(s_tag_data const *function, real value)
{
	s_function_header const *header = (s_function_header const *)function->address;
	if (!(header->flags & k_function_output_mask))
	{
		real lo = header->bounds.lo;
		real hi = header->bounds.hi;
		real t = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
		return (hi - lo) * t + lo;
	}
	return value;
}

// Evaluates a function at an input and maps the result to its output bounds, or returns it as it is if the
// output is a color. A function without data gives 0.
// @retail 0x13bb90
real tag_function_evaluate(s_tag_data const *function, real input, real range)
{
	if (function->address && function->size > 0)
	{
		real value = tag_function_evaluate_fraction(function, input, range);
		s_function_header const *header = (s_function_header const *)function->address;
		if (!(header->flags & k_function_output_mask))
		{
			real lo = header->bounds.lo;
			real hi = header->bounds.hi;
			value = 0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value);
			value = (hi - lo) * value + lo;
		}
		return value;
	}
	return 0.0f;
}

extern real const g_tag_function_color_blend_scale = 16384.0f;

/* Blends two packed colors channel by channel in fixed point, with rounding. t is 0 for the first and 1 for
   the second. */
static __forceinline dword pixel32_interpolate(real t, dword second, dword first)
{
	__int64 zero = 0;
	__int64 rounding = 0x0001000100010001;

	__asm
	{
		movd mm0, first
		movd mm1, second
		punpcklbw mm0, zero
		punpcklbw mm1, zero
		movss xmm2, t
		mulss xmm2, g_tag_function_color_blend_scale
		cvtps2pi mm2, xmm2
		pshufw mm2, mm2, 0
		psubw mm1, mm0
		psllw mm1, 3
		pmulhw mm1, mm2
		paddw mm1, rounding
		psraw mm1, 1
		paddw mm0, mm1
		packuswb mm0, mm0
		movd eax, mm0
		emms
	}
}

/* A packed color without any red, green and blue: only the alpha in the top byte is set. */
#define k_opaque_black 0xff000000

/* The pragma keeps the frame pointer, to match the original's code. */
#pragma optimize("y", off)
// Maps a fraction to a packed color, or to gray for scalar output after the constant case below.
// Two colors use entries 0 and 3. Three use 0, 1 and 3. The colors are spaced evenly.
// Returns white if the function has no data.
// @retail 0x13bc00
dword tag_function_get_packed_color(s_tag_data const *function, real input)
{
	dword result = 0xffffffff;
	s_function_header const *header = (s_function_header const *)function->address;

	if (header && function->size > 0)
	{
		// A constant function gives its first entry, unless it has two ranges and more than one color.
		if (header->type == _function_constant && (!(header->flags & _function_has_two_ranges_flag) ||
			(header->flags & k_function_output_mask) <= (_function_output_color_constant << k_function_output_shift)))
		{
			result = header->colors[0];
			goto done;
		}

		input = 0.0f > input ? 0.0f : (input > 1.0f ? 1.0f : input);

		switch (header->flags >> k_function_output_shift)
		{
		case _function_output_scalar:
		{
			byte intensity = (byte)real_to_long(input * 255.0f);
			result = k_opaque_black | (intensity << 16) | (intensity << 8) | intensity;
			goto done;
		}
		case _function_output_color_constant:
			result = header->colors[0];
			goto done;
		case _function_output_color_2:
			result = pixel32_interpolate(input, header->colors[3], header->colors[0]);
			goto done;
		case _function_output_color_3:
		{
			input *= 2.0;
			long index = real_floored_to_long(input);
			input -= index;
			dword a;
			dword b;
			if (index >= 2)
			{
				input = 1.0f;
				goto upper;
			}
			if (index == 0)
			{
				a = header->colors[0];
				b = header->colors[1];
			}
			else
			{
			upper:
				a = header->colors[1];
				b = header->colors[3];
			}
			result = pixel32_interpolate(input, b, a);
			goto done;
		}
		case _function_output_color_4:
		{
			input *= 3.0;
			long index = real_floored_to_long(input);
			input -= index;
			if (index >= 3)
			{
				input = 1.0f;
				index = 2;
			}
			result = pixel32_interpolate(input, header->colors[index + 1], header->colors[index]);
			goto done;
		}
		}
	}

done:
	return result;
}
#pragma optimize("y", on)

/* Opaque white. Here it is the color of a function without data. */
color4f const *g_color_argb_white = &g_color_opaque_white;

// As tag_function_get_packed_color, but gives the color as three reals.
// @retail 0x13be80
void tag_function_get_color(s_tag_data const *function, real input, color3f *color)
{
	if (function->address && function->size > 0)
	{
		unpack_color3f(tag_function_get_packed_color(function, input), color);
	}
	else
	{
		*color = *(color3f const *)&g_color_argb_white->red;
	}
}
