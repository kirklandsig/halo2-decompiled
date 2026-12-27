/* Evaluates the curves that tags keep for values such as light intensity and particle color. The curve first gives
   a fraction. That becomes a number between two endpoints or a color from a palette.
   A curve can have two ranges, two sets of parameters that the caller blends between. tag_function_data.h
   has the records. */

#ifndef TAG_FUNCTION_H
#define TAG_FUNCTION_H

#include "base_definitions.h"

struct s_tag_data;
struct color3f;

/* Evaluates the curve in an s_tag_data at an input and returns a fraction in [0, 1]. range blends the two ranges
   if present, 0 for the first and 1 for the second. The clamp comes after the blend. A constant returns the blend
   fraction or zero for a single range. Empty data and the multi-key and multi-spline types give zero. */
real __fastcall tag_function_evaluate_fraction(void const *function, real input, real range);

/* Maps a fraction to a value between the curve's scalar endpoints, after clamping it to [0, 1].
   For color output returns the fraction unchanged, even outside that interval.
   The caller has to make sure that the curve has a header. */
real __fastcall tag_function_scale_to_bounds(s_tag_data const *function, real fraction);

/* Evaluates the curve with the same range blend as tag_function_evaluate_fraction. Returns the
   scaled value for a scalar or the fraction for a color. A function without data gives 0. */
real __fastcall tag_function_evaluate(s_tag_data const *function, real input, real range);

/* Map a fraction to packed ARGB. A constant returns colors[0] unless it has two ranges and multiple
   colors. For a scalar constant this reads the bits of the first scalar endpoint as a color.
   Otherwise clamp to [0, 1] and interpolate evenly spaced colors or give opaque gray for a scalar.
   Empty data gives opaque white. */
dword __fastcall tag_function_get_packed_color(s_tag_data const *function, real fraction);

/* Map the fraction as in tag_function_get_packed_color and write red, green and blue in [0, 1], dropping alpha. */
void __fastcall tag_function_get_color(s_tag_data const *function, real fraction, color3f *color);

#endif
