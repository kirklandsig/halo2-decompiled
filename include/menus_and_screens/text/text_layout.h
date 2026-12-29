/* The style of the text that is drawn next (font, colors and alignment), and two questions about a string:
   whether its glyphs are loaded, and how much room it takes. Both look at up to 2047 characters after
   decoding the game's text escapes. */

#ifndef TEXT_LAYOUT_H
#define TEXT_LAYOUT_H

#include "base_definitions.h"

enum e_text_justification
{
	_text_justification_left = 0,
	_text_justification_right,
	_text_justification_center
};

/* The first slot of g_font_index_table, which text uses until another font is set. Menu titles and buttons
   without a font of their own use k_ui_default_label_font (window_channels.h) instead. */
enum { k_interface_default_font = 0 };

/* Wrap at the edge of the text rectangle. */
enum { k_text_wraps_flag = 1 << 0 };

struct color4f;
struct short_rectangle2d;

/* Sets the text color, darkening it when red, green and blue all exceed 0.68. */
void __fastcall text_set_color(color4f const *color);

/* Resets the style to the first font, left justified, with no tab stops and brightness-limited white. */
void __fastcall text_style_reset();

/* Copy up to sixteen horizontal positions in unscaled pixels, measured from x = 0 rather than
   the left edge of the text rectangle. A count of zero clears the stops. */
void __fastcall text_set_tab_stops(short const *tab_stops, short count);

/* Sets the text color with each channel kept from 0 to 1, but without the limit on brightness. */
void __fastcall text_set_color_unlimited(color4f const *color);

/* Sets the shadow color of text, or turns the shadow off when none is given. */
void __fastcall text_set_shadow_color(color4f const *shadow_color);

/* Selects the font for subsequent text. Font arguments select slots 0 through 10 in g_font_index_table.
   Waits for a pending load and selects the slot even if no load has started. */
void __fastcall text_set_font(long font);

/* Sets the font, colors, justification and flags without changing indents or tab stops.
   The layout code saves the style argument in the text iterator but does not use it to place glyphs.
   A null shadow color disables the shadow. */
void __fastcall text_set_style(
	long font, long style, long justification, dword flags, color4f const *color, color4f const *shadow_color);

/* Requests missing glyphs and returns true if all glyphs checked have their headers and pixels.
   Returns false if any are missing. Without a font header it skips the test and returns true.
   A failed font load can still supply a header. */
bool __fastcall text_string_is_ready(word const *string, long font);

/* Requests missing glyphs in the current text style's font and returns true if all glyphs checked are ready.
   Like text_string_is_ready, returns true without a font header. */
bool __fastcall text_string_is_ready_as_styled(word const *string);

/* Measures the scaled text as it would lie inside bounds, without drawing it.
   ink_bounds encloses the visible glyphs, with an extra pixel
   at the right and bottom. With no visible glyphs, left and top remain SHRT_MAX, right and bottom SHRT_MIN.
   cursor_bounds is the place of a cursor at the end of the text, one pixel wide and as high as the unscaled font. It
   stands at the pen, the point where the next character would go.
   If the font has no header, the pen stays at the top left of bounds and cursor_bounds uses the heights
   left by the last measurement, or zero before the first. */
void __fastcall text_measure_string(
	word const *text, short_rectangle2d const *bounds, short_rectangle2d *ink_bounds,
	short_rectangle2d *cursor_bounds, real scale);

#endif
