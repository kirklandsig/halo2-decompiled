// @flags /O2 /arch:SSE /Gr
/* Tag functions: curves in the tags that turn an input into a number or a color. A function is a block of
   bytes: a header (s_function_header), then the parameters of its type, once for each range. A function has
   one range, or two that the caller blends between. Start at tag_function_evaluate.
   The public calls also accept generic tag blocks (s_tag_data). The s_function_data view names the header
   at the same address. tag_function_evaluate_fraction holds the curves themselves and gives a fraction from 0 to 1.
   tag_function_evaluate turns that into a number, tag_function_get_packed_color into a color.
   tag_function_get_control_point finds a point of a curve that is given by points. */

#include "square_root_estimate.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "x87_round.h"
#include "real_math_types.h"
#include "globals.h"
#include "particle_properties.h"
#include "tag_function.h"
#include "curve_tables.h"
#include "shader_pass_parameters.h"
#include "color_conversion.h"
#include "tag_function_data.h"
#include "estimate_instructions.h"

// How many reals each type of function has per range, and the numbers that go with the points and the colors.
// A linear range starts with two points.
enum
{
	k_control_point_width = sizeof(point2f) / sizeof(real),
	k_function_control_points = 4,
	k_transition_parameters = 2,
	k_periodic_parameters = 4,
	k_linear_parameters = 6,
	k_key_parameters = 20,
	k_multi_key_parameters = 32,
	k_multi_spline_parameters = 4,
	k_spline_parameters = 12,
	k_exponent_parameters = 3,
	k_red_shift = 16,
	k_green_shift = 8,
	k_three_color_segments = 2,
	k_four_color_segments = 3
};

#define k_opaque_black 0xff000000
#define k_opaque_white 0xffffffff
#define k_color_channel_max 255.0f
#define k_three_color_input_scale 2.0
#define k_four_color_input_scale 3.0
#define k_color_rounding_per_word 0x0001000100010001

// The four key points are followed by the terms for three straight segments. Entries 1 to 3 of each array belong
// to the segments: the input where the segment starts, 1 divided by its length along the input, and its rise.
// heights[0] is the height at the start of the curve. Nothing here reads entry 0 of the other two arrays.
struct s_function_linear_keys
{
	point2f points[k_function_control_points];
	real starts[k_function_control_points];
	real inverse_lengths[k_function_control_points];
	real heights[k_function_control_points];
};
CHECK_SIZE(s_function_linear_keys, k_key_parameters * sizeof(real));

// Field offsets are converted to counts of reals because parameters advances by k_key_parameters to the second range.
#define KEY_TERM(field, index) parameters[(long)offsetof(s_function_linear_keys, field) / (long)sizeof(real) + (index)]

// Each range of the exponent type gives 1 if its exponent is closer to 0 than this. It also gives 1 if
// its exponent is negative and the input is closer to 0 than this. The spline tests compare squared
// lengths, and the difference between two of them, against the same threshold.
#define k_function_epsilon 0.0001f

/* A spline with its first range: the four control points, then the coefficients of the cubic, highest power
   first. */
struct s_function_spline
{
	s_function_header header;
	point2f points[k_function_control_points];
	real coefficients[4];
};
CHECK_SIZE(s_function_spline, sizeof(s_function_header) + k_spline_parameters * sizeof(real));

/* The number of real parameters that each function type has per range. */
extern byte const g_tag_function_parameter_count_table[k_number_of_function_types] =
{
	0, 1, k_transition_parameters, k_periodic_parameters, k_linear_parameters, k_key_parameters,
	k_multi_key_parameters, k_spline_parameters, k_multi_spline_parameters, k_exponent_parameters, k_spline_parameters
};

// Approximates the square root of numerator / divisor. Halves the numerator's exponent for its root and multiplies
// by the reciprocal square root of the divisor, which one instruction estimates.
static __forceinline real square_root_ratio_approximate(real numerator, real divisor)
{
	real root;
	*(long *)&root = (*(long *)&numerator >> 1) + k_square_root_exponent_bias;
	real denominator = divisor;
	real reciprocal;

	__asm
	{
		ESTIMATE_INVERSE_ROOT_XMM0_FROM(denominator)
		movss reciprocal, xmm0
	}
	return root * reciprocal;
}

// The squared length of a segment from its two components.
static inline real length_squared_components(real delta_x, real delta_y)
{
	return delta_x * delta_x + delta_y * delta_y;
}

// Blends from first to second as fraction goes from 0 to 1.
static inline real interpolate_linear(real first, real second, real fraction)
{
	return (1.0f - fraction) * first + second * fraction;
}

// Finds a control point of one range of a function whose parameters start with points: the linear types and
// the splines. Returns NULL for other types.
// @retail 0x13bec0
point2f *tag_function_get_control_point(s_function_data const *function, byte range_index, byte point_index)
{
	byte type = function->header->type;
	if (type >= _function_linear && (type <= _function_multi_spline || type == _function_spline_with_input_power))
	{
		s_function_header *header = function->header;
		return (point2f *)((real *)(header + 1) + g_tag_function_parameter_count_table[header->type] * range_index +
			point_index * (long)k_control_point_width);
	}
	return NULL;
}

// Evaluates a function at an input and limits the result to 0 to 1. range, from 0 to 1, blends between the
// two ranges, if the function has them. A constant function gives range itself, or 0 without two ranges.
// The two multi types, and a function without data, give 0.
// @retail 0x13b390
real tag_function_evaluate_fraction(void const *function, real input, real range)
{
	s_function_data const *curve_data = (s_function_data const *)function;
	real result = 0.0f;

	if (curve_data->header && curve_data->size > 0)
	{
		s_function_header const *header = curve_data->header;
		real const *parameters = (real const *)(header + 1);

		// Evaluate the first range, then blend in the second if the tag supplies one.
		switch (header->type)
		{
		case _function_identity:
			result = input;
			break;

		case _function_constant:
			if (header->flags & k_function_has_two_ranges_flag)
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
			// Each range selects its own transition between its endpoints.
			real transition = curve_evaluate_transition(input, header->curve_types[0]);
			result = (parameters[1] - parameters[0]) * transition + parameters[0];
			if (header->flags & k_function_has_two_ranges_flag)
			{
				parameters += (long)k_transition_parameters;
				transition = curve_evaluate_transition(input, header->curve_types[1]);
				real second_result = (parameters[1] - parameters[0]) * transition + parameters[0];
				result = interpolate_linear(result, second_result, range);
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
			if (header->flags & k_function_has_two_ranges_flag)
			{
				parameters += (long)k_exponent_parameters;
				real second_result;
				exponent = parameters[2];
				if (fabs(exponent) < k_function_epsilon || (0.0f > exponent && fabs(input) < k_function_epsilon))
				{
					second_result = 1.0f;
				}
				else
				{
					second_result = (real)((parameters[1] - parameters[0]) * pow(input, exponent) + parameters[0]);
				}
				result = interpolate_linear(result, second_result, range);
			}
			break;
		}

		case _function_periodic:
		{
			// Scale and offset the phase before mapping the wave to its output interval.
			real wave = curve_evaluate_periodic(header->curve_types[0], parameters[0] * input + parameters[1]);
			result = (parameters[3] - parameters[2]) * wave + parameters[2];
			if (header->flags & k_function_has_two_ranges_flag)
			{
				parameters += (long)k_periodic_parameters;
				wave = curve_evaluate_periodic(header->curve_types[1], parameters[0] * input + parameters[1]);
				real second_result = (parameters[3] - parameters[2]) * wave + parameters[2];
				result = interpolate_linear(result, second_result, range);
			}
			break;
		}

		case _function_linear:
			// The parameters after the two points are the slope and the offset.
			result = parameters[4] * input + parameters[5];
			if (header->flags & k_function_has_two_ranges_flag)
			{
				parameters += (long)k_linear_parameters;
				result = interpolate_linear(result, parameters[4] * input + parameters[5], range);
			}
			break;

		case _function_linear_key:
		{
			// Add each segment's rise to the starting height in proportion to the distance traveled.
			real progress;
			progress = (input - KEY_TERM(starts, 1)) * KEY_TERM(inverse_lengths, 1);
			real first_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
			progress = (input - KEY_TERM(starts, 2)) * KEY_TERM(inverse_lengths, 2);
			real second_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
			progress = (input - KEY_TERM(starts, 3)) * KEY_TERM(inverse_lengths, 3);
			real third_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
			result = KEY_TERM(heights, 3) * third_fraction + KEY_TERM(heights, 2) * second_fraction +
				KEY_TERM(heights, 1) * first_fraction + KEY_TERM(heights, 0);
			if (header->flags & k_function_has_two_ranges_flag)
			{
				parameters += (long)k_key_parameters;
				progress = (input - KEY_TERM(starts, 1)) * KEY_TERM(inverse_lengths, 1);
				first_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
				progress = (input - KEY_TERM(starts, 2)) * KEY_TERM(inverse_lengths, 2);
				second_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
				progress = (input - KEY_TERM(starts, 3)) * KEY_TERM(inverse_lengths, 3);
				third_fraction = 0.0f > progress ? 0.0f : (progress > 1.0f ? 1.0f : progress);
				real second_result = KEY_TERM(heights, 3) * third_fraction + KEY_TERM(heights, 2) * second_fraction +
					KEY_TERM(heights, 1) * first_fraction + KEY_TERM(heights, 0);
				result = interpolate_linear(result, second_result, range);
			}
			break;
		}

		case _function_spline:
		case _function_spline_with_input_power:
		{
			// _function_spline_with_input_power raises the input to the ratio of the lengths of the first and the
			// last segment between control points. A tiny last segment skips the power. Otherwise a tiny first
			// segment selects the end, and nearly equal lengths skip the power.
			real t = input;
			if (header->type == _function_spline_with_input_power)
			{
				point2f const *p0 = tag_function_get_control_point(curve_data, 0, 0);
				point2f const *p1 = tag_function_get_control_point(curve_data, 0, 1);
				point2f const *p2 = tag_function_get_control_point(curve_data, 0, 2);
				point2f const *p3 = tag_function_get_control_point(curve_data, 0, 3);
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
						real adjusted = (real)pow(input, ratio);
						t = 0.0f > adjusted ? 0.0f : (adjusted > 1.0f ? 1.0f : adjusted);
					}
				}
			}

			// Both spline types store the cubic coefficients after their control points.
			real const *coefficients = ((s_function_spline const *)header)->coefficients;
			real t2 = t * t;
			real t3 = t2 * t;
			result = coefficients[1] * t2 + coefficients[2] * t + coefficients[0] * t3 + coefficients[3];
			if (header->flags & k_function_has_two_ranges_flag)
			{
				coefficients += (long)k_spline_parameters;
				// The second range inherits the first range's t unless it computes a new one.
				if (header->type == _function_spline_with_input_power)
				{
					point2f const *p0 = tag_function_get_control_point(curve_data, 1, 0);
					point2f const *p1 = tag_function_get_control_point(curve_data, 1, 1);
					point2f const *p2 = tag_function_get_control_point(curve_data, 1, 2);
					point2f const *p3 = tag_function_get_control_point(curve_data, 1, 3);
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
							real adjusted = (real)pow(input, ratio);
							t = 0.0f > adjusted ? 0.0f : (adjusted > 1.0f ? 1.0f : adjusted);
						}
					}
					t2 = t * t;
					t3 = t2 * t;
				}
				real second_result = coefficients[1] * t2 + coefficients[2] * t + coefficients[0] * t3 + coefficients[3];
				result = interpolate_linear(result, second_result, range);
			}
			break;
		}
		default:
			goto done;
		}
	}

done:
	// Clamp only after blending the two ranges.
	return 0.0f > result ? 0.0f : (result > 1.0f ? 1.0f : result);
}

#undef KEY_TERM

// Maps a value from 0 to 1 to the output bounds of the function. If the output is a color, the value is
// returned as it is.
// @retail 0x13bb40
real tag_function_scale_to_bounds(s_tag_data const *function, real fraction)
{
	s_function_header const *header = ((s_function_data const *)function)->header;
	if (!(header->flags & k_function_output_kind_mask))
	{
		real lo = header->bounds.lo;
		real hi = header->bounds.hi;
		real t = 0.0f > fraction ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
		return (hi - lo) * t + lo;
	}
	return fraction;
}

// Evaluates a function at an input and maps the result to its output bounds, or returns it as it is if the
// output is a color. A function without data gives 0.
// @retail 0x13bb90
real tag_function_evaluate(s_tag_data const *function, real input, real range)
{
	if (function->address && function->size > 0)
	{
		real value = tag_function_evaluate_fraction(function, input, range);
		s_function_header const *header = ((s_function_data const *)function)->header;
		if (!(header->flags & k_function_output_kind_mask))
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

// Blends two packed colors, all four channels at once, and returns the blend, which the assembly leaves in eax. A
// fraction of 0 gives first, 1 gives second. The fraction is stored in units of 1/16384.
// Shuffle mask 0 copies its low word to all four channels. Shifting each difference left by three
// before taking the high half of the product gives twice the desired change. Adding one to each word
// and shifting right by one rounds the change.
static __forceinline dword pixel32_interpolate(real fraction, dword second, dword first)
{
	__int64 zero = 0;
	__int64 rounding = k_color_rounding_per_word;

	__asm
	{
		movd mm0, first
		movd mm1, second
		punpcklbw mm0, zero
		punpcklbw mm1, zero
		movss xmm2, fraction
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

/* The pragma keeps the frame pointer, to match the original's code. */
#pragma optimize("y", off)
// Maps a fraction to a packed color of the function's palette, or to a gray if the function gives numbers. Constant
// functions are an exception, explained below.
// Two colors use entries 0 and 3. Three use 0, 1 and 3. The colors are spaced evenly.
// Returns white if the function has no data.
// @retail 0x13bc00
dword tag_function_get_packed_color(s_tag_data const *function, real fraction)
{
	dword result = k_opaque_white;
	s_function_header const *header = ((s_function_data const *)function)->header;

	if (header && function->size > 0)
	{
		// Even a scalar constant returns the first four bytes of the bounds as a packed color here.
		// Only a two-range constant with multiple colors goes on to interpolate.
		if (header->type == _function_constant && (!(header->flags & k_function_has_two_ranges_flag) ||
			(header->flags & k_function_output_kind_mask) <= (_function_output_color_constant << k_function_output_shift)))
		{
			result = header->colors[0];
			goto done;
		}

		fraction = 0.0f > fraction ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);

		// Scalar output uses equal RGB channels. Color output interpolates between adjacent stops.
		switch (header->flags >> k_function_output_shift)
		{

		case _function_output_scalar:
		{
			byte intensity = (byte)real_to_long(fraction * k_color_channel_max);
			result = k_opaque_black | (intensity << (long)k_red_shift) | (intensity << (long)k_green_shift) | intensity;
			goto done;
		}

		case _function_output_color_constant:
			result = header->colors[0];
			goto done;

		case _function_output_color_2:
			result = pixel32_interpolate(fraction, header->colors[3], header->colors[0]);
			goto done;

		case _function_output_color_3:
		{
			// The middle stop uses slot one. The last stop skips slot two.
			fraction *= k_three_color_input_scale;
			long segment = real_floored_to_long(fraction);
			fraction -= segment;
			dword start_color;
			dword end_color;
			if (segment >= k_three_color_segments)
			{
				fraction = 1.0f;
				goto upper;
			}
			if (segment == 0)
			{
				start_color = header->colors[0];
				end_color = header->colors[1];
			}
			else
			{
			upper:
				start_color = header->colors[1];
				end_color = header->colors[3];
			}
			result = pixel32_interpolate(fraction, end_color, start_color);
			goto done;
		}

		case _function_output_color_4:
		{
			// At the upper endpoint use the end of the last segment.
			fraction *= k_four_color_input_scale;
			long segment = real_floored_to_long(fraction);
			fraction -= segment;
			if (segment >= k_four_color_segments)
			{
				fraction = 1.0f;
				segment = k_four_color_segments - 1;
			}
			result = pixel32_interpolate(fraction, header->colors[segment + 1], header->colors[segment]);
			goto done;
		}
		}
	}

done:
	return result;
}
#pragma optimize("y", on)

// A missing color curve gives white.
color4f const *g_color_argb_white = &g_color_opaque_white;

// Maps a fraction to a color as tag_function_get_packed_color does, but gives it as three reals.
// @retail 0x13be80
void tag_function_get_color(s_tag_data const *function, real fraction, color3f *color)
{
	if (function->address && function->size > 0)
	{
		unpack_color3f(tag_function_get_packed_color(function, fraction), color);
	}
	else
	{
		*color = g_color_argb_white->rgb;
	}
}
