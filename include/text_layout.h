/* The style of the text that is drawn next (font, colors, shadow, justification and tab stops) and the
   layout of text: splitting it into lines, placing each character and measuring the result. */

#ifndef TEXT_LAYOUT_H
#define TEXT_LAYOUT_H

#include "base_definitions.h"

struct color4f;
struct short_rectangle2d;

/* Sets the text color, darkened if all its channels are brighter than text may be. */
void __fastcall text_set_color(color4f const *color);

/* Resets the style to the first font, left justified, with no tab stops and brightness-limited white. */
void __fastcall text_style_reset();

/* Sets the tab stops of the text style, at most sixteen. */
void __fastcall text_set_tab_stops(short const *tab_stops, short count);

/* Sets the text color with each channel kept from 0 to 1, but without the limit on brightness. */
void __fastcall text_set_color_unlimited(color4f const *color);

/* Sets the shadow color of text, or turns the shadow off when none is given. */
void __fastcall text_set_shadow_color(color4f const *shadow_color);

/* Waits for a pending font load and selects the font even if no load has started. */
void __fastcall text_set_font(long font);

enum e_text_justification
{
	_text_justification_left = 0,
	_text_justification_right,
	_text_justification_center
};

/* the flags of text_set_style: lines go on below at the edge of the bounds */
enum { k_text_wraps_flag = 1 << 0 };

/* Sets the whole style of the text that follows. Without a shadow color there is no shadow. */
void __fastcall text_set_style(
	long font, long style, long justification, dword flags, color4f const *color, color4f const *shadow_color);

/* Asks for the characters of the text that the font cache lacks, and returns whether it has them all. */
bool __fastcall text_string_is_ready(word const *string, long font);

/* Does the same as text_string_is_ready with the font of the text style. */
bool __fastcall text_string_is_ready_as_styled(word const *string);

/* Measures a string laid out in a rectangle: the rectangle around its characters, and one a pixel wide and as high as
   the font at the place where the text ends. Only the first characters of a very long text count. */
void __fastcall text_measure_string(
	word const *text, short_rectangle2d const *bounds, short_rectangle2d *ink_bounds, short_rectangle2d *line_bounds,
	real scale);

#endif
