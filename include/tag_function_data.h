/* The data of a tag function: a curve in a tag that turns an input into a number or a color.
   src/tag_function.cpp evaluates it. */

#ifndef TAG_FUNCTION_DATA_H
#define TAG_FUNCTION_DATA_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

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

/* The kinds of output: a number between the minimum and the maximum, or one to four colors */
enum
{
	_function_output_scalar = 0,
	_function_output_color_constant,
	_function_output_color_2,
	_function_output_color_3,
	_function_output_color_4
};

/* The flags of a function: whether it has two ranges, and in the high four bits the kind of its output */
enum
{
	k_function_has_two_ranges_flag = 1,  /* and the caller blends between them */
	k_function_output_kind_mask = 0xf0,
	k_function_output_shift = 4,
};

/* The start of a function's data. The curve runs from 0 to 1. A function that gives a number maps it to the
   range held here. A function that gives a color keeps the colors in the same place. */
struct s_function_header
{
	byte type;
	union
	{
		byte flags;
		struct
		{
			byte range_flags : 4;
			byte output_kind : 4;
		};
	};
	byte function_type[2];  /* the transition or periodic curve of each range */
	union
	{
		struct
		{
			real minimum;
			real maximum;
		};
		real_bounds bounds;
		dword colors[4];
	};
};
CHECK_SIZE(s_function_header, 0x14);
CHECK_OFFSET(s_function_header, flags, 1);
CHECK_OFFSET(s_function_header, minimum, 4);
CHECK_OFFSET(s_function_header, maximum, 8);

/* a function held in tag data (size, then address) */
struct s_function_data
{
	long size;
	s_function_header *header;

	/* A numeric curve can store its larger endpoint in minimum. Color curves always return 1 here. */
	real get_range_maximum()
	{
		real minimum = (header->output_kind == _function_output_scalar) ? header->minimum : 0.0f;
		real maximum = (header->output_kind == _function_output_scalar) ? header->maximum : 1.0f;
		return (minimum > maximum) ? minimum : maximum;
	}
};

#endif
