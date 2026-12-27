// @flags /O2 /Ob1 /arch:SSE /Gr
/* Sets the text style, checks whether glyphs are loaded and lays out text for drawing or measurement.
   A glyph is the image the font supplies for a character.
   The style selects the font, colors, shadow, justification and tab stops.
   Start at text_layout_lines, near the end, to see how the game splits text into lines and places
   each character. A callback draws one character at a time.
   Start at text_string_is_ready to see how the game requests missing glyphs. */

#include "base_definitions.h"
#include "font_prediction_argument.h"
#include "real_math_types.h"
#include "globals.h"
#include "font_loading.h"
#include "camera_storage.h"
#include "text_style_clear.h"
#include <limits.h>
#include <string.h>
#include "text_layout.h"
#include "font_character_loading.h"
#include "font_cache_characters.h"
#include "unicode_strings.h"
#include "unicode_characters.h"
#include "user_interface_text_parser.h"

enum
{
	k_maximum_tab_stops = (long)NUMBEROF(g_text_draw_state.tab_stops),
	k_text_character_capacity = 0x800,
	k_color_channel_bits = 8
};

#define k_color_channel_scale 255.0f

s_draw_string_globals g_text_draw_state;

/* the rectangle around the characters measured so far, and the heights of their font above and below the
   baseline */
struct s_text_bounds
{
	short_rectangle2d rectangle;
	short ascending_height;
	short descending_height;
};

s_text_bounds g_text_measured_bounds;

/* What text_layout_line_characters calls for each glyph that shows (text_measure_add_glyph names the arguments). */
typedef void (__stdcall *text_glyph_callback)(long, long, long, long, long,
	real, real, real, real, real, real, real, long, long);
void __stdcall text_layout_lines(text_glyph_callback callback, short_rectangle2d const *bounds,
	short *end_position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text);

// Expands the ink bounds for each visible glyph, adding one pixel at the right and bottom before
// converting the scaled edges to whole pixels.
// @retail 0x13e8e0
void __stdcall text_measure_add_glyph(long iterator, long font, long character, long color, long shadow,
	real glyph_x, real glyph_y, real source_x, real source_y, real width, real height, real scale,
	long vertex_proc, long vertex_proc_parameter)
{
	s_font_header *header = font_get(g_font_index_table[font]);
	real right = glyph_x + width * scale + 1.0f;
	real bottom = glyph_y + height * scale + 1.0f;
	if (g_text_measured_bounds.rectangle.left > glyph_x)
		g_text_measured_bounds.rectangle.left = (short)glyph_x;
	if (g_text_measured_bounds.rectangle.top > glyph_y)
		g_text_measured_bounds.rectangle.top = (short)glyph_y;
	if (right > g_text_measured_bounds.rectangle.right)
		g_text_measured_bounds.rectangle.right = (short)right;
	if (bottom > g_text_measured_bounds.rectangle.bottom)
		g_text_measured_bounds.rectangle.bottom = (short)bottom;
	if (header)
	{
		g_text_measured_bounds.ascending_height = header->ascending_height;
		g_text_measured_bounds.descending_height = header->descending_height;
	}
}

// Measures decoded characters laid out in a rectangle. ink_bounds encloses the visible glyphs.
// If none show, its left and top stay at SHRT_MAX and its right and bottom at SHRT_MIN.
// line_bounds is the one-pixel-wide cursor at the final pen position. Without a font header its height
// comes from the heights that the last measurement left.
// @retail 0x13ea60
void text_measure_characters(short_rectangle2d const *bounds, short_rectangle2d *ink_bounds,
	short_rectangle2d *line_bounds, dword const *text, real scale)
{
	short position[2];
	s_font_header *header = font_get(g_font_index_table[g_text_draw_state.font]);
	g_text_measured_bounds.rectangle.top = SHRT_MAX;
	g_text_measured_bounds.rectangle.left = SHRT_MAX;
	g_text_measured_bounds.rectangle.bottom = SHRT_MIN;
	g_text_measured_bounds.rectangle.right = SHRT_MIN;
	if (header)
	{
		g_text_measured_bounds.ascending_height = header->ascending_height;
		g_text_measured_bounds.descending_height = header->descending_height;
	}
	text_layout_lines(text_measure_add_glyph, bounds, position, NULL, 0, scale, text);
	line_bounds->left = position[0];
	line_bounds->right = position[0] + 1;
	line_bounds->top = position[1] - g_text_measured_bounds.ascending_height;
	line_bounds->bottom = position[1] + g_text_measured_bounds.descending_height;
	*ink_bounds = g_text_measured_bounds.rectangle;
}

// For colors in the usual range, cap the darkest RGB channel and scale the others with it.
#define k_maximum_text_brightness 0.68f

// Sets the text color, darkened if all three RGB channels are brighter than text may be.
// @retail 0x13ec70
void text_set_color(color4f const *color)
{
	color4f limited_color = *color;
	bool is_too_bright = true;
	is_too_bright &= limited_color.red > k_maximum_text_brightness;
	is_too_bright &= limited_color.green > k_maximum_text_brightness;
	is_too_bright &= limited_color.blue > k_maximum_text_brightness;
	if (is_too_bright)
	{
		real minimum = limited_color.green > limited_color.blue ? limited_color.blue : limited_color.green;
		minimum = limited_color.red > minimum ?
			(limited_color.green > limited_color.blue ? limited_color.blue : limited_color.green) : limited_color.red;
		if (k_maximum_text_brightness > minimum)
			minimum = k_maximum_text_brightness;
		else if (minimum > 1.0f)
			minimum = 1.0f;
		real scale = k_maximum_text_brightness / minimum;
		limited_color.red *= scale;
		limited_color.green *= scale;
		limited_color.blue *= scale;
	}
	text_set_color_unlimited(&limited_color);
}

// Resets the style to the first font, left justified, with no tab stops and brightness-limited white.
// @retail 0x13e8a0
void text_style_reset()
{
	text_style_clear();
}

// Sets the tab stops of the text style, at most sixteen.
// @retail 0x13eb20
void text_set_tab_stops(short const *tab_stops, short count)
{
	g_text_draw_state.tab_stop_count = count > k_maximum_tab_stops ? k_maximum_tab_stops : count;
	if (g_text_draw_state.tab_stop_count > 0)
	{
		memcpy(g_text_draw_state.tab_stops, tab_stops, g_text_draw_state.tab_stop_count * sizeof(short));
	}
}

// Sets the text color with each channel kept from 0 to 1, but without the limit on brightness.
// @retail 0x13eb60
void text_set_color_unlimited(color4f const *color)
{
	bool valid =
		color->alpha >= 0.0f && 1.0f >= color->alpha &&
		color->red >= 0.0f && 1.0f >= color->red &&
		color->green >= 0.0f && 1.0f >= color->green &&
		color->blue >= 0.0f && 1.0f >= color->blue;

	g_text_draw_state.color = *color;
	if (!valid)
	{
		if (0.0f > g_text_draw_state.color.alpha)
			g_text_draw_state.color.alpha = 0.0f;
		else if (g_text_draw_state.color.alpha > 1.0f)
			g_text_draw_state.color.alpha = 1.0f;
		if (0.0f > g_text_draw_state.color.red)
			g_text_draw_state.color.red = 0.0f;
		else if (g_text_draw_state.color.red > 1.0f)
			g_text_draw_state.color.red = 1.0f;
		if (0.0f > g_text_draw_state.color.green)
			g_text_draw_state.color.green = 0.0f;
		else if (g_text_draw_state.color.green > 1.0f)
			g_text_draw_state.color.green = 1.0f;
		if (0.0f > g_text_draw_state.color.blue)
			g_text_draw_state.color.blue = 0.0f;
		else if (g_text_draw_state.color.blue > 1.0f)
			g_text_draw_state.color.blue = 1.0f;
	}
}

// Sets the shadow color of text, or turns the shadow off when none is given.
// @retail 0x13ed50
void text_set_shadow_color(color4f const *shadow_color)
{
	if (shadow_color)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *shadow_color;
	}
	else
	{
		g_text_draw_state.shadow = false;
	}
}

// Selects the font for subsequent text. It waits for a pending load but selects the font
// even if no load has started.
// @retail 0x13ed90
void text_set_font(long font)
{
	font_get(g_font_index_table[font]);
	g_text_draw_state.font = font;
}

// Select the font, colors and line layout together. Omitting the shadow color turns shadows off.
// @retail 0x13edb0
void text_set_style(long font, long style, long justification, dword flags, color4f const *color,
	color4f const *shadow_color)
{
	font_get(g_font_index_table[font]);
	g_text_draw_state.font = font;
	text_set_color(color);
	if (shadow_color)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *shadow_color;
	}
	else
	{
		g_text_draw_state.shadow = false;
	}
	g_text_draw_state.style = style;
	g_text_draw_state.justification = justification;
	g_text_draw_state.flags = flags;
}

/* What text_iterator_next found in the text. */
enum
{
	_text_token_end = 0,
	_text_token_newline,
	_text_token_tab,
	_text_token_justification,
	_text_token_character,
};

#pragma pack(push, 2)
// A walk over decoded text, one token at a time (text_iterator_next). check_breaks enables wrapping.
// can_break marks a possible break before the current glyph.
struct s_text_iterator
{
	long font;
	s_font_header *active_font;
	dword const *string;
	short index;
	short style;
	short justification;
	dword character;
	dword previous_character;
	bool can_break;
	bool check_breaks;
	long token;
	long previous_token;
	dword color;
	dword shadow_tint;
};
#pragma pack(pop)

// Packs a color into 32 bits, with alpha in the highest byte and blue in the lowest.
static __forceinline dword alpha_rgb_to_pixel32(real alpha, real const *rgb)
{
	dword pixel = (long)(alpha * k_color_channel_scale);
	pixel = (pixel << k_color_channel_bits) | (long)(rgb[0] * k_color_channel_scale);
	pixel = (pixel << k_color_channel_bits) | (long)(rgb[1] * k_color_channel_scale);
	pixel = (pixel << k_color_channel_bits) | (long)(rgb[2] * k_color_channel_scale);
	return pixel;
}

// Sets up a walk over decoded characters and returns true if font_get supplies a font header.
// Returns false without a header. A failed font load can still supply one.
// The shadow is never more opaque than the text.
// @retail 0x13f470
bool text_iterator_initialize(s_text_iterator *iterator, long font, short justification, dword const *string,
	short style, color4f const *color, bool const *shadow, color4f const *shadow_color)
{
	memset(iterator, 0, sizeof(*iterator));
	iterator->string = string;
	iterator->style = style;
	iterator->justification = justification;
	iterator->font = font;
	iterator->index = 0;
	iterator->can_break = false;
	iterator->check_breaks = (bool)(g_text_draw_state.flags & k_text_wraps_flag);
	iterator->color = alpha_rgb_to_pixel32(color->alpha, &color->red);
	if (*shadow)
	{
		real alpha = shadow_color->alpha > color->alpha ? color->alpha : shadow_color->alpha;
		iterator->shadow_tint = alpha_rgb_to_pixel32(alpha, &shadow_color->red);
	}
	else
	{
		iterator->shadow_tint = 0;
	}
	iterator->active_font = font_get(g_font_index_table[font]);
	return iterator->active_font != NULL;
}

// Reads the next token: a character, a tab, a new line, a change of justification or the end. Only a carriage
// return starts a new line, and line feeds are skipped.
// @retail 0x13f5a0
void text_iterator_next(s_text_iterator *iterator)
{
	long character;
	long token;

	do
	{
		character = iterator->string[iterator->index++];
		switch (character)
		{
		case 0:
			token = _text_token_end;
			break;
		case '\t':
			token = _text_token_tab;
			break;
		case '\n':
			token = NONE;
			break;
		case '\r':
			token = _text_token_newline;
			break;
		case _text_character_left:
			iterator->justification = _text_justification_left;
			token = _text_token_justification;
			break;
		case _text_character_right:
			iterator->justification = _text_justification_right;
			token = _text_token_justification;
			break;
		case _text_character_center:
			iterator->justification = _text_justification_center;
			token = _text_token_justification;
			break;
		default:
			if (iterator->check_breaks)
			{
				utf32 previous = { iterator->character };
				utf32 next = { character };
				iterator->can_break = unicode_line_break_allowed(previous, next);
			}
			else
			{
				iterator->can_break = false;
			}
			token = _text_token_character;
			break;
		}
	} while (token == NONE);

	// Kerning adjusts the spacing between a pair of characters. The token two steps back
// determines whether the preceding character can serve as the first of the pair.
	if (iterator->previous_token != _text_token_character)
	{
		iterator->previous_character = 0;
	}
	else
	{
		iterator->previous_character = iterator->character;
	}
	iterator->character = character;
	iterator->previous_token = iterator->token;
	iterator->token = token;
}

// Requests missing glyphs and returns true if every character checked has its header and pixels.
// Returns false if any still need loading. If font_get returns no header, the loop never runs
// and the result stays true.
// @retail 0x13eeb0
bool text_characters_are_ready(dword const *string, long font)
{
	bool result = true;
	s_text_iterator iterator;

	if (text_iterator_initialize(&iterator, font, (short)g_text_draw_state.justification, string,
		(short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow,
		&g_text_draw_state.drop_shadow_tint))
	{
		for (;;)
		{
			text_iterator_next(&iterator);
			if (iterator.token == _text_token_character)
			{
				s_font_prediction_argument character_argument = { iterator.character };
				s_font_prediction_argument font_argument = { font };
				if (!font_cache_predict_character(font_argument, character_argument))
				{
					result = false;
				}
			}
			else if (iterator.token == _text_token_end)
			{
				break;
			}
		}
	}

	return result;
}

// Widen each code unit and expand the game's | escapes. An unknown escape leaves both
// characters in the string. Reserve the last slot for the terminator.
static __forceinline void unicode_string_to_characters(long maximum_count, word const *source, dword *destination)
{
	while (maximum_count > 0)
	{
		if (maximum_count == 1)
		{
			*destination = 0;
			break;
		}

		dword character;
		word const *next = source + 1;
		word code_unit = *source;
		if (code_unit == '|')
		{
			bool found = false;
			word escape_character = *next;
			character = unicode_escape_character_lookup(escape_character, &found);
			if (found)
			{
				next++;
			}
		}
		else
		{
			character = code_unit;
		}

		source = next;
		*destination = character;
		if (!character)
		{
			break;
		}
		destination++;
		maximum_count--;
	}
}

// Requests missing glyphs and returns true if all glyphs checked are ready or the font has no header.
// Checks up to 2047 decoded characters. Each glyph needs both its header and its pixels.
// @retail 0x13ee20
bool text_string_is_ready(word const *string, long font)
{
	dword characters[k_text_character_capacity];
	unicode_string_to_characters(k_text_character_capacity, string, characters);
	return text_characters_are_ready(characters, font);
}

// Requests missing glyphs in the current text style's font and returns true if all glyphs checked are ready.
// Like text_string_is_ready, checks up to 2047 decoded characters and returns true without a font header.
// @retail 0x13ef30
bool text_string_is_ready_as_styled(word const *string)
{
	return text_string_is_ready(string, g_text_draw_state.font);
}

/* The characters that the game's fonts have for its icons, and a stretch of them that are drawn like letters. */
enum
{
	k_first_icon_character = k_first_private_use_character,
	k_last_icon_character = 0xe3ff,
	k_first_plain_icon_character = _text_glyph_battle_rifle,
	k_last_plain_icon_character = _text_glyph_silenced_smg
};

/* Tells whether a character is an icon with colors of its own, which the text color does not tint. The characters
   listed here take the color of the text like letters. */
// @retail 0x13f660
bool text_character_is_colored_icon(utf32 codepoint)
{
	long character = codepoint.value;
	bool result = false;

	if (character >= k_first_plain_icon_character && character <= k_last_plain_icon_character)
	{
		return false;
	}

	if (character >= k_first_icon_character && character <= k_last_icon_character)
	{
		switch (character)
		{
		case _text_glyph_wink:
		case _text_glyph_grin:
		case _text_glyph_straight_face:
		case _text_glyph_tongue_out:
		case _text_glyph_unknown_text_color:
		case _text_glyph_left_trigger:
		case _text_glyph_right_trigger:
		case _text_glyph_dpad_up:
		case _text_glyph_dpad_down:
		case _text_glyph_dpad_left:
		case _text_glyph_dpad_right:
		case _text_glyph_start_button:
		case _text_glyph_back_button:
		case _text_glyph_left_thumb:
		case _text_glyph_right_thumb:
		case _text_glyph_left_stick:
		case _text_glyph_right_stick:
		case _text_glyph_left_stick_frame_0:
		case _text_glyph_left_stick_frame_1:
		case _text_glyph_left_stick_frame_2:
		case _text_glyph_right_stick_frame_0:
		case _text_glyph_right_stick_frame_1:
		case _text_glyph_right_stick_frame_2:
			return false;
		default:
			result = true;
			break;
		}
	}

	return result;
}

/* The width of the measured text and the index where measurement resumes. */
struct s_text_line_measurement
{
	real width;
	long resume_index;
};

// Measures a span of text and returns its width and the index where the next span starts.
// A tab, a carriage return, a change of justification, the end of the text or a wrap ends
// the span. A change of justification starts the next span at the top of the same column
// in the same row.
// The iterator stays at the token that ends measurement. If a wrap selects an earlier
// break, text_layout_lines resets only the index. It keeps the token and character history.
// Each glyph contributes three distances. The advance is how far the font moves the pen
// for that character. The bearing is the offset from the pen to the left edge of the image.
// Kerning adjusts the spacing between the two characters.
// After the first glyph, a step to or past the right edge adds nothing to the measured width.
// Drawing still advances the pen for that glyph if it stays in the span.
// With wrapping off, the search continues. With wrapping on, the line ends at the last usable
// break. If there is none, the glyph stays in the span to draw and the next line begins just
// after it.
// Drawing clips the glyph at its unscaled width and height. Scaling the clipped image can
// carry it past the bounds.
// @retail 0x13ef40
s_text_line_measurement text_measure_line(s_text_iterator *iterator, point2f const *position, box2f const *bounds,
	real scale)
{
	long resume_index = 0;
	real width = 0.0f;
	long break_index = 0;
	long glyph_count = 0;
	real break_width;
	bool done = false;

	do
	{
		bool saved_break_selected = false;
		text_iterator_next(iterator);
		if (iterator->token == _text_token_character)
		{
			s_font_cache_flags flags = { true, true };
			s_font_character_header *header = font_cache_get_character_header(iterator->font, iterator->character,
				flags);
			if (header)
			{
				real kerning = font_get_kerning(iterator->active_font, iterator->previous_character,
					iterator->character) * scale;
				real bearing_x = header->bearing_x * scale;
				real advance = (short)header->advance_width * scale;
				// The right-edge test repeats the glyph advance calculation to match the original's code.
				real edge_advance = (short)header->advance_width * scale;

				// Save the width before this glyph in case the next word does not fit.
				if (iterator->can_break)
				{
					break_index = resume_index;
					break_width = width;
				}

				// Always accept the first glyph so even a narrow column makes progress.
				if (!(bounds->x1 > position->x + edge_advance + bearing_x + kerning + width) && glyph_count)
				{
					if (g_text_draw_state.flags & k_text_wraps_flag)
					{
						if (break_index > 0)
						{
							resume_index = break_index;
							width = break_width;
							saved_break_selected = true;
						}
						done = true;
					}
				}
				else
				{
					width = advance + bearing_x + kerning + width;
					glyph_count++;
				}
			}
		}
		else
			done = true;

		// A saved break may be earlier than the token that ended measurement.
		if (!saved_break_selected)
			resume_index = iterator->index;
	} while (!done);
	s_text_line_measurement result = { width, resume_index };
	return result;
}

#define k_least_text_coordinate -32768.0f
#define k_greatest_text_coordinate 32767.0f

enum
{
	k_last_control_character = 31,
	k_pixel_color_mask = 0xffffff
};

// Places characters from first through end_index - 1 and calls back for each visible glyph.
// Each unscaled image is clipped to the intersection of the bounds and the clip rectangle.
// An empty intersection leaves position unchanged.
// @retail 0x13f700
void text_layout_line_characters(box2f const *bounds, box2f const *clip, short first,
	text_glyph_callback callback, point2f *position, dword color, dword shadow,
	dword const *text, short end_index, real scale)
{
	// Intersect the line bounds with the optional clip rectangle.
	real left = k_least_text_coordinate;
	real top = k_least_text_coordinate;
	real right = k_greatest_text_coordinate;
	real bottom = k_greatest_text_coordinate;
	if (bounds)
	{
		if (bounds->x0 > left)
			left = bounds->x0;
		if (bounds->x1 < right)
			right = bounds->x1;
		if (bounds->y0 > top)
			top = bounds->y0;
		if (bounds->y1 < bottom)
			bottom = bounds->y1;
	}
	if (clip)
	{
		if (clip->x0 > left)
			left = clip->x0;
		if (clip->x1 < right)
			right = clip->x1;
		if (clip->y0 > top)
			top = clip->y0;
		if (clip->y1 < bottom)
			bottom = clip->y1;
	}

	// Replay just the measured span, skipping control characters.
	if (right > left && bottom > top)
	{
		s_text_iterator iterator;
		if (text_iterator_initialize(&iterator, g_text_draw_state.font, (short)g_text_draw_state.justification, text,
			(short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow,
			&g_text_draw_state.drop_shadow_tint))
		{
			iterator.index = first;
			while (iterator.index < end_index)
			{
				text_iterator_next(&iterator);
				if (!iterator.character)
					break;
				if (iterator.token == _text_token_character &&
					((long)iterator.character < 0 || (long)iterator.character > k_last_control_character))
				{
					s_font_cache_flags flags = { true, true };
					s_font_character_header *header = font_cache_get_character_header(iterator.font, iterator.character,
						flags);
					if (header)
					{
						real source_x = 0.0f;
						real source_y = 0.0f;
						real width = header->width;
						real height = header->height;
						real kerning = font_get_kerning(iterator.active_font, iterator.previous_character,
							iterator.character) * scale;
						real bearing_x = header->bearing_x * scale;

						// Place the glyph relative to the baseline. Clipping the left or top
						// also moves the start of the source image.
						real x = position->x + bearing_x + kerning;
						real y = position->y - header->bearing_y * scale;
						// Clipping uses unscaled dimensions before measurement and drawing scale them, as in the original.
						if (x + width > right)
							width = right - x;
						if (x < left)
						{
							source_x = left - x;
							x = left;
							width -= source_x;
						}
						if (y + height > bottom)
							height = bottom - y;
						if (y < top)
						{
							source_y = top - y;
							y = top;
							height -= source_y;
						}

						// Preserve the colors of icons by drawing them with a white tint.
						if (width > 0.0f && height > 0.0f)
						{
							dword pixel = color;
							utf32 codepoint = { iterator.character };
							if (text_character_is_colored_icon(codepoint))
								pixel |= k_pixel_color_mask;
							callback((long)&iterator, iterator.font, iterator.character, pixel, shadow,
								x, y, source_x, source_y, width, height, scale,
								(long)g_text_draw_state.vertex_proc, g_text_draw_state.vertex_proc_parameter);
						}

						// Even a fully clipped glyph advances the pen.
						position->x = (short)header->advance_width * scale + position->x + bearing_x + kerning;
					}
				}
			}
		}
	}
}

// Lays out decoded text in lines and tab columns and calls callback for each visible glyph. Each column wraps
// independently, and the next row starts below the tallest column. If supplied, end_position receives the
// final x coordinate and baseline, or the top left of bounds if the font has no header.
// @retail 0x13f0e0
void __stdcall text_layout_lines(text_glyph_callback callback, short_rectangle2d const *bounds,
	short *end_position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text)
{
	long column = 0;
	long row_start = 0;
	long most_wraps = 0;
	long column_wraps = 0;
	point2f position = { (real)bounds->left, (real)bounds->top };
	s_text_iterator iterator;
	if (!text_iterator_initialize(&iterator, g_text_draw_state.font, (short)g_text_draw_state.justification, text,
		(short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow,
		&g_text_draw_state.drop_shadow_tint))
		goto done;
	do
	{
		long first = iterator.index;
		long justification = iterator.justification;

		// Indent only the first column. The first row keeps the first-line indent through every wrap.
// A carriage return starts a new row with the hanging indent. Tab stops bound the other columns.
		box2f line_bounds = { (real)bounds->left, (real)bounds->right, (real)bounds->top, (real)bounds->bottom };
		if (g_text_draw_state.tab_stop_count > 0)
		{
			if ((short)column != 0)
				line_bounds.x0 = g_text_draw_state.tab_stops[(short)column - 1] * scale;
			else
			{
				if ((short)row_start != 0)
					line_bounds.x0 += g_text_draw_state.hanging_indent * scale;
				else
					line_bounds.x0 += g_text_draw_state.first_line_indent * scale;
			}
			if ((short)column < g_text_draw_state.tab_stop_count)
				line_bounds.x1 = g_text_draw_state.tab_stops[(short)column] * scale;
		}
		else
		{
			if ((short)row_start != 0)
				line_bounds.x0 += g_text_draw_state.hanging_indent * scale;
			else
				line_bounds.x0 += g_text_draw_state.first_line_indent * scale;
		}

		// Find the baseline from the row start and the wraps in this column.
		s_font_header *header = iterator.active_font;
		position.x = header->horizontal_inset * scale + line_bounds.x0;
		long height = header->descending_height + line_gap;
		height += header->leading_height;
		long ascent = header->ascending_height;
		height += ascent;
		position.y = (ascent + height * ((short)column_wraps + (short)row_start)) * scale + line_bounds.y0;

		// Measure before justifying so the pen starts at the aligned left edge.
		s_text_line_measurement measured = text_measure_line(&iterator, &position, &line_bounds, scale);
		header = iterator.active_font;
		switch (justification)
		{
		case _text_justification_right:
			// Only the left inset scales, as in the original. The subtraction and addition preserve rounding.
			position.x =
				line_bounds.x1 - line_bounds.x0 + line_bounds.x0 - measured.width - header->horizontal_inset;
			break;
		case _text_justification_center:
			position.x = (line_bounds.x1 - line_bounds.x0 - measured.width) * 0.5f + line_bounds.x0;
			break;
		}

		// Only replay lines whose baseline falls above the bottom edge.
		if (line_bounds.y1 > position.y)
		{
			box2f clip_bounds;
			box2f const *clipping;
			if (clip)
			{
				clip_bounds.x0 = clip->left;
				clip_bounds.x1 = clip->right;
				clip_bounds.y0 = clip->top;
				clip_bounds.y1 = clip->bottom;
				clipping = &clip_bounds;
			}
			else
				clipping = NULL;
			text_layout_line_characters(&line_bounds, clipping, (short)first, callback, &position, iterator.color,
				iterator.shadow_tint, text, (short)measured.resume_index, scale);
		}
		iterator.index = (short)measured.resume_index;

		// Tabs with a stop left return to the top of the row. A newline skips the tallest column.
		switch (iterator.token)
		{
		case _text_token_character:
			column_wraps++;
			if ((short)column_wraps > (short)most_wraps)
				most_wraps = column_wraps;
			break;
		case _text_token_tab:
			if ((short)column < g_text_draw_state.tab_stop_count)
			{
				column++;
				column_wraps = 0;
			}
			break;
		case _text_token_newline:
			column = 0;
			row_start += most_wraps + 1;
			most_wraps = 0;
			column_wraps = 0;
			break;
		case _text_token_justification:
			column_wraps = 0;
			break;
		case _text_token_end:
			goto done;
		}
	} while (iterator.token != _text_token_end);
done:
	if (end_position)
	{
		end_position[0] = (short)position.x;
		end_position[1] = (short)position.y;
	}
}

// Decodes the string and measures up to 2047 characters with text_measure_characters.
// @retail 0x13e9c0
void text_measure_string(word const *text, short_rectangle2d const *bounds, short_rectangle2d *ink_bounds,
	short_rectangle2d *line_bounds, real scale)
{
	dword characters[k_text_character_capacity];
	unicode_string_to_characters(k_text_character_capacity, text, characters);
	text_measure_characters(bounds, ink_bounds, line_bounds, characters, scale);
}
