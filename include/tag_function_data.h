/* A tag stores the curve header followed by one or two sets of parameters.
   Both ranges share the same scalar endpoints or palette. */

#ifndef TAG_FUNCTION_DATA_H
#define TAG_FUNCTION_DATA_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* The type selects the parameter layout. g_tag_function_parameter_count_table in tag_function.cpp
   gives the number of reals per range. */
enum
{
	_function_identity = 0,
	_function_constant,  /* the input changes nothing */
	_function_transition,
	_function_periodic,  /* a curve that repeats */
	_function_linear,
	_function_linear_key,
	_function_multi_linear_key,
	_function_spline,
	_function_multi_spline,
	_function_exponent,
	_function_spline2,
	k_number_of_function_types
};

/* Output is a scalar or a palette of one to four colors. */
enum
{
	_function_output_scalar = 0,
	_function_output_color_constant,
	_function_output_color_2,
	_function_output_color_3,
	_function_output_color_4
};

/* The low four bits hold flags. The high four select the output. */
enum
{
	k_function_has_two_ranges_flag = 1,  /* and the caller blends between them */
	k_function_output_kind_mask = 0xf0,
	k_function_output_shift = 4,
	k_function_range_count = 2,
	k_function_color_count = 4
};

/* The curve gives a fraction in [0, 1]. For scalar output, 0 maps to minimum and 1 to maximum.
   The endpoints can be in descending order. Color output uses the same bytes for its palette. */
struct s_function_header
{
	byte type;
	union
	{
		byte flags;
		struct
		{
			byte range_flags : k_function_output_shift;
			byte output_kind : k_function_output_shift;
		};
	};
	byte function_type[k_function_range_count];  /* the transition or periodic curve of each range */
	union
	{
		struct
		{
			real minimum;
			real maximum;
		};
		real_bounds bounds;
		dword colors[k_function_color_count]; /* Two stops use slots 0 and 3. Three use 0, 1 and 3. */
	};
};
CHECK_SIZE(s_function_header, 0x14);
CHECK_OFFSET(s_function_header, flags, 1);
CHECK_OFFSET(s_function_header, minimum, 4);
CHECK_OFFSET(s_function_header, maximum, 8);

/* An s_tag_data block with a typed pointer to the curve header. The particle system uses it to bound emitter scale. */
struct s_function_data
{
	long size; // Bytes including the header.
	s_function_header *header;

	/* Requires a header. Return the larger scalar endpoint, or 1 for color output. */
	real get_range_maximum()
	{
		real minimum = (header->output_kind == _function_output_scalar) ? header->minimum : 0.0f;
		real maximum = (header->output_kind == _function_output_scalar) ? header->maximum : 1.0f;
		return (minimum > maximum) ? minimum : maximum;
	}
};

#endif
