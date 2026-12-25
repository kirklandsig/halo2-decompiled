/* Tag functions: curves in the tags that turn an input into a number or a color. */

#ifndef TAG_FUNCTION_H
#define TAG_FUNCTION_H

#include "base_definitions.h"

struct s_tag_data;
struct color3f;

/* Evaluates a function at an input and limits the result to 0 to 1. range, from 0 to 1, blends between the
   two ranges, if the function has them. */
real __fastcall tag_function_evaluate_fraction(void const *function, real input, real range);

/* Maps a value from 0 to 1 to the output bounds of the function. If the output is a color, the value is
   returned as it is. */
real __fastcall tag_function_scale_to_bounds(s_tag_data const *function, real value);

/* Evaluates a function at an input and maps the result to its output bounds, or returns it as it is if the
   output is a color. A function without data gives 0. */
real __fastcall tag_function_evaluate(s_tag_data const *function, real input, real range);

/* Maps a fraction to a packed color. Returns white if the function has no data. */
dword __fastcall tag_function_get_packed_color(s_tag_data const *function, real input);

/* As tag_function_get_packed_color, but gives the color as three reals. */
void __fastcall tag_function_get_color(s_tag_data const *function, real input, color3f *color);

#endif
