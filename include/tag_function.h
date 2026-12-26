/* Tag curves control values such as light intensity and particle color. A curve can blend two ranges. */

#ifndef TAG_FUNCTION_H
#define TAG_FUNCTION_H

#include "base_definitions.h"

struct s_tag_data;
struct color3f;

/* Read an s_tag_data, blend the two ranges if present (0 for the first, 1 for the second),
   then clamp to [0, 1]. A constant returns the blend fraction or zero for a single range.
   Empty data and the multi-key and multi-spline types give zero. */
real __fastcall tag_function_evaluate_fraction(void const *function, real input, real range);

/* Requires a header. Clamp the fraction to [0, 1] and map it between the scalar endpoints.
   For color output return the fraction unchanged, even outside that interval. */
real __fastcall tag_function_scale_to_bounds(s_tag_data const *function, real fraction);

/* Evaluates the curve with the same range blend as tag_function_evaluate_fraction. Returns the
   scaled value for a scalar or the fraction for a color. A function without data gives 0. */
real __fastcall tag_function_evaluate(s_tag_data const *function, real input, real range);

/* Map a fraction to packed ARGB. A constant returns colors[0] unless it has two ranges and multiple
   colors. For a scalar constant this reads the bits of the first scalar endpoint as a color.
   Otherwise clamp to [0, 1] and interpolate evenly spaced colors or give opaque gray for a scalar.
   Empty data gives opaque white. */
dword __fastcall tag_function_get_packed_color(s_tag_data const *function, real input);

/* Map the fraction as in tag_function_get_packed_color and write red, green and blue in [0, 1], dropping alpha. */
void __fastcall tag_function_get_color(s_tag_data const *function, real input, color3f *color);

#endif
