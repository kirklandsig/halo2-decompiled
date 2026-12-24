// @flags /O2 /Ob1 /arch:SSE /Gr
/* The style of the text that is drawn next (font, colors, shadow, justification and tab stops) and the layout
   of text: splitting it into lines, placing each character and measuring the result. The drawing itself is
   done by a callback, which gets one character at a time. */

#include "base_definitions.h"
#include "font_prediction_argument.h"
#include "real_math_types.h"
#include "globals.h"
#include "font_loading.h"
#include "render_view_records.h"
#include "text_style_clear.h"
#include <string.h>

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

typedef void (__stdcall *text_glyph_callback)(long, long, long, long, long,
	real, real, real, real, real, real, real, long, long);
void __stdcall text_layout_lines(text_glyph_callback callback, short_rectangle2d const *bounds,
	short *position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text);

// Grows the measured bounds by one character. text_layout_lines calls it for each character of a text that is
// being measured.
// @retail 0x13e8e0
void __stdcall text_measure_add_glyph(long unknown0, long font, long unknown2, long unknown3, long unknown4,
	real x, real y, real unknown7, real unknown8, real width, real height, real scale, long unknown12, long unknown13)
{
	s_font_header *header = font_get(g_font_index_table[font]);
	real right = x + width * scale + 1.0f;
	real bottom = y + height * scale + 1.0f;
	if (g_text_measured_bounds.rectangle.left > x)
		g_text_measured_bounds.rectangle.left = (short)x;
	if (g_text_measured_bounds.rectangle.top > y)
		g_text_measured_bounds.rectangle.top = (short)y;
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

// Measures decoded characters laid out in a rectangle. ink_bounds is the rectangle around the characters, and
// line_bounds is one pixel wide and as high as the font, at the place where the text ends.
// @retail 0x13ea60
void text_measure_characters(short_rectangle2d const *bounds, short_rectangle2d *ink_bounds,
	short_rectangle2d *line_bounds, dword const *text, real scale)
{
	short position[2];
	s_font_header *header = font_get(g_font_index_table[g_text_draw_state.font]);
	g_text_measured_bounds.rectangle.top = 32767;
	g_text_measured_bounds.rectangle.left = 32767;
	g_text_measured_bounds.rectangle.bottom = -32768;
	g_text_measured_bounds.rectangle.right = -32768;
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

void text_set_color_unlimited(color4f const *color);

/* The limit for the brightness of text. A color with all channels above it is scaled down until the darkest
   channel has this value. */
#define k_maximum_text_brightness 0.68f

// Sets the text color, darkened if all its channels are brighter than text may be.
// @retail 0x13ec70
void text_set_color(color4f const *color)
{
	color4f c = *color;
	bool is_too_bright = true;
	is_too_bright &= c.red > k_maximum_text_brightness;
	is_too_bright &= c.green > k_maximum_text_brightness;
	is_too_bright &= c.blue > k_maximum_text_brightness;
	if (is_too_bright)
	{
		real minimum = c.green > c.blue ? c.blue : c.green;
		minimum = c.red > minimum ? (c.green > c.blue ? c.blue : c.green) : c.red;
		if (k_maximum_text_brightness > minimum)
			minimum = k_maximum_text_brightness;
		else if (minimum > 1.0f)
			minimum = 1.0f;
		real scale = k_maximum_text_brightness / minimum;
		c.red *= scale;
		c.green *= scale;
		c.blue *= scale;
	}
	text_set_color_unlimited(&c);
}

// Clears the text style: first font, no tab stops, left justified, in white.
// @retail 0x13e8a0
void text_style_reset()
{
	text_style_clear();
}

// Sets the tab stops of the text style, at most sixteen.
// @retail 0x13eb20
void text_set_tab_stops(short const *tab_stops, short count)
{
	g_text_draw_state.tab_stop_count = count > 16 ? 16 : count;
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
void text_set_shadow_color(color4f const *field_24)
{
	if (field_24)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *field_24;
	}
	else
	{
		g_text_draw_state.shadow = false;
	}
}

// Loads a font and selects it for the text that follows.
// @retail 0x13ed90
void text_set_font(long font)
{
	font_get(g_font_index_table[font]);
	g_text_draw_state.font = font;
}

// Sets the whole style of the text that follows. The justification is 0 for left, 1 for right and 2 for
// center. Bit 0 of the flags wraps lines at the edge of the bounds. Without a shadow color there is no
// shadow.
// @retail 0x13edb0
void text_set_style(long font, long style, long justification, dword flags, color4f const *color, color4f const *field_24)
{
	font_get(g_font_index_table[font]);
	g_text_draw_state.font = font;
	text_set_color(color);
	if (field_24)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *field_24;
	}
	else
	{
		g_text_draw_state.shadow = false;
	}
	g_text_draw_state.style = style;
	g_text_draw_state.justification = justification;
	g_text_draw_state.flags = flags;
}

#include "unicode_characters.h"

bool font_cache_predict_character(s_font_prediction_argument font_index, s_font_prediction_argument character);
long unicode_escape_character_lookup(word character, bool *found);
bool unicode_line_break_allowed(utf32 previous, utf32 character);

enum
{
	_text_token_end = 0,
	_text_token_newline,
	_text_token_tab,
	_text_token_justification,
	_text_token_character,
};

/* the characters that change the justification, which the escapes |l, |r and |c stand for */
enum
{
	_text_character_left = 0xe405,
	_text_character_right,
	_text_character_center
};

#pragma pack(push, 2)
/* A walk over a string of utf32 characters, token by token. can_break tells whether a line may end before the
   current character, which is only found out if check_breaks is set. */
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
	dword pixel = (long)(alpha * 255.0f);
	pixel = (pixel << 8) | (long)(rgb[0] * 255.0f);
	pixel = (pixel << 8) | (long)(rgb[1] * 255.0f);
	pixel = (pixel << 8) | (long)(rgb[2] * 255.0f);
	return pixel;
}

// Starts a walk over decoded characters. The shadow is never more opaque than the text. Returns false if the
// font is not loaded.
// @retail 0x13f470
bool text_iterator_initialize(s_text_iterator *iterator, long font, short justification, dword const *string, short style, color4f const *color, bool const *shadow, color4f const *field_24)
{
	memset(iterator, 0, sizeof(*iterator));
	iterator->string = string;
	iterator->style = style;
	iterator->justification = justification;
	iterator->font = font;
	iterator->index = 0;
	iterator->can_break = false;
	iterator->check_breaks = (bool)(g_text_draw_state.flags & 1);
	iterator->color = alpha_rgb_to_pixel32(color->alpha, &color->red);
	if (*shadow)
	{
		real alpha = field_24->alpha > color->alpha ? color->alpha : field_24->alpha;
		iterator->shadow_tint = alpha_rgb_to_pixel32(alpha, &field_24->red);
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
			iterator->justification = 0;
			token = _text_token_justification;
			break;
		case _text_character_right:
			iterator->justification = 1;
			token = _text_token_justification;
			break;
		case _text_character_center:
			iterator->justification = 2;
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

// Returns whether all the decoded characters are loaded, and asks the font cache to load those that are not.
// @retail 0x13eeb0
bool text_characters_are_ready(dword const *string, long font)
{
	bool result = true;
	s_text_iterator iterator;

	if (text_iterator_initialize(&iterator, font, (short)g_text_draw_state.justification, string, (short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow, &g_text_draw_state.drop_shadow_tint))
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

/* Copies a string into utf32 characters and decodes the escapes that start with '|'. An unknown escape gives
   the '|' itself. The copy holds at most maximum_count characters with the closing zero. */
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
		word c = *source;
		if (c == '|')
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
			character = c;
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

// Returns whether all characters of a string are loaded, and asks the font cache to load those that are not.
// @retail 0x13ee20
bool text_string_is_ready(word const *string, long font)
{
	dword characters[0x800];
	unicode_string_to_characters(0x800, string, characters);
	return text_characters_are_ready(characters, font);
}

// Does the same as text_string_is_ready with the font of the text style.
// @retail 0x13ef30
bool text_string_is_ready_as_styled(word const *string)
{
	return text_string_is_ready(string, g_text_draw_state.font);
}

/* Tells whether a character of the private range 0xe000 to 0xe3ff is an icon with colors of its own, which
   the text color does not tint. The characters listed here take the color of the text like letters. */
// @retail 0x13f660
bool text_character_is_colored_icon(utf32 codepoint)
{
	long character = codepoint.value;
	bool result = false;

	if (character >= 0xe112 && character <= 0xe12b)
	{
		return false;
	}

	if (character >= 0xe000 && character <= 0xe3ff)
	{
		switch (character)
		{
		case 0xe000:
		case 0xe001:
		case 0xe002:
		case 0xe004:
		case 0xe008:
		case 0xe106:
		case 0xe107:
		case 0xe108:
		case 0xe109:
		case 0xe10a:
		case 0xe10b:
		case 0xe10c:
		case 0xe10d:
		case 0xe10e:
		case 0xe10f:
		case 0xe110:
		case 0xe111:
		case 0xe12c:
		case 0xe12d:
		case 0xe12e:
		case 0xe12f:
		case 0xe130:
		case 0xe131:
			return false;
		default:
			result = true;
			break;
		}
	}

	return result;
}

/* the size of a character in pixels, how far it moves the text on, its offset from the place where it is
   drawn (bearings, two shorts) and where its pixels are in the font file */
struct s_font_character_header
{
	word advance_width;
	word pixels_size;
	short width;
	short height;
	byte bearings[4];
	dword pixels_offset;
};

struct s_text_cached_character
{
	byte unknown00[0x10];
	long state;
	byte unknown14[8];
	s_font_character_header header;
	byte unknown2c[0xc];
};

extern s_record_pool *g_font_glyph_records;
struct s_font_cache_flags
{
	dword wait : 1;
	dword create : 1;
};
long font_cache_get_character(long font_index, long character, s_font_cache_flags flags);
bool font_cache_character_load_pixels(long datum_index, s_font_cache_flags flags);
s_font_character_header *font_cache_get_character_header(long font_index, long character, s_font_cache_flags flags);
short font_get_kerning(s_font_header const *header, dword first_character, dword second_character);

struct s_text_line_measurement
{
	real width;
	long index;
};

/* Measures one line, up to the next token that is not a character or to the character that passes the right
   edge. Returns the width and the index at which the next line starts. If the style wraps lines, the line
   ends at the last place where it may break, or behind the character that passed the edge if there is none.
   Otherwise the walk goes on, but characters past the edge do not add to the width. The advance is computed
   twice to match the original's code. */
// @retail 0x13ef40
s_text_line_measurement text_measure_line(s_text_iterator *iterator, point2f const *position, box2f const *bounds, real scale)
{
	long index = 0;
	real width = 0.0f;
	long break_index = 0;
	long count = 0;
	real break_width;
	bool done = false;
	do
	{
		bool wrapped = false;
		text_iterator_next(iterator);
		if (iterator->token == _text_token_character)
		{
			s_font_cache_flags flags = { true, true };
			s_font_character_header *header = font_cache_get_character_header(iterator->font, iterator->character, flags);
			if (header)
			{
				real kerning = font_get_kerning(iterator->active_font, iterator->previous_character, iterator->character) * scale;
				real offset = *(short *)header->bearings * scale;
				real advance = (short)header->advance_width * scale;
				real edge_advance = (short)header->advance_width * scale;
				if (iterator->can_break)
				{
					break_index = index;
					break_width = width;
				}
				if (!(bounds->x1 > position->x + edge_advance + offset + kerning + width) && count)
				{
					if (g_text_draw_state.flags & 1)
					{
						if (break_index > 0)
						{
							index = break_index;
							width = break_width;
							wrapped = true;
						}
						done = true;
					}
				}
				else
				{
					width = advance + offset + kerning + width;
					count++;
				}
			}
		}
		else
			done = true;
		if (!wrapped)
			index = iterator->index;
	} while (!done);
	s_text_line_measurement result = { width, index };
	return result;
}

// Places the characters of a line from the index first up to last, clips them to the bounds and the clip
// rectangle, and calls back for each that is still visible. position moves on to the end of the line.
// @retail 0x13f700
void text_layout_line_characters(box2f const *bounds, box2f const *clip, short first,
	text_glyph_callback callback, point2f *position, dword color, dword shadow,
	dword const *text, short last, real scale)
{
	real left = -32768.0f;
	real top = -32768.0f;
	real right = 32767.0f;
	real bottom = 32767.0f;
	if (bounds)
	{
		if (bounds->x0 > left) left = bounds->x0;
		if (bounds->x1 < right) right = bounds->x1;
		if (bounds->y0 > top) top = bounds->y0;
		if (bounds->y1 < bottom) bottom = bounds->y1;
	}
	if (clip)
	{
		if (clip->x0 > left) left = clip->x0;
		if (clip->x1 < right) right = clip->x1;
		if (clip->y0 > top) top = clip->y0;
		if (clip->y1 < bottom) bottom = clip->y1;
	}
	if (right > left && bottom > top)
	{
		s_text_iterator iterator;
		if (text_iterator_initialize(&iterator, g_text_draw_state.font, (short)g_text_draw_state.justification, text,
			(short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow, &g_text_draw_state.drop_shadow_tint))
		{
			iterator.index = first;
			while (iterator.index < last)
			{
				text_iterator_next(&iterator);
				if (!iterator.character)
					break;
				if (iterator.token == _text_token_character && ((long)iterator.character < 0 || (long)iterator.character > 31))
				{
					s_font_cache_flags flags = { true, true };
					s_font_character_header *header = font_cache_get_character_header(iterator.font, iterator.character, flags);
					if (header)
					{
						real source_x = 0.0f;
						real source_y = 0.0f;
						real width = header->width;
						real height = header->height;
						real kerning = font_get_kerning(iterator.active_font, iterator.previous_character, iterator.character) * scale;
						real offset = *(short *)header->bearings * scale;
						real x = position->x + offset + kerning;
						real y = position->y - *(short *)(header->bearings + 2) * scale;
						if (x + width > right) width = right - x;
						if (x < left)
						{
							source_x = left - x;
							x = left;
							width -= source_x;
						}
						if (y + height > bottom) height = bottom - y;
						if (y < top)
						{
							source_y = top - y;
							y = top;
							height -= source_y;
						}
						if (width > 0.0f && height > 0.0f)
						{
							dword pixel = color;
							utf32 codepoint = { iterator.character };
							if (text_character_is_colored_icon(codepoint)) pixel |= 0xffffff;
							callback((long)&iterator, iterator.font, iterator.character, pixel, shadow,
								x, y, source_x, source_y, width, height, scale,
								(long)g_text_draw_state.vertex_proc, g_text_draw_state.vertex_proc_parameter);
						}
						position->x = (short)header->advance_width * scale + position->x + offset + kerning;
					}
				}
			}
		}
	}
}

// Lays out text in a rectangle and calls back for each character. A piece of text between two tabs has the
// columns between its tab stops as bounds and may wrap into lines of its own. A new line starts below the
// longest piece. end_position, if given, gets the x and the baseline of the end of the text.
// @retail 0x13f0e0
void __stdcall text_layout_lines(text_glyph_callback callback, short_rectangle2d const *bounds,
	short *end_position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text)
{
	long tab = 0;
	long line = 0;
	long maximum_lines = 0;
	long wrapped_line = 0;
	point2f position = { (real)bounds->left, (real)bounds->top };
	s_text_iterator iterator;
	if (!text_iterator_initialize(&iterator, g_text_draw_state.font, (short)g_text_draw_state.justification, text,
		(short)g_text_draw_state.style, &g_text_draw_state.color, &g_text_draw_state.shadow, &g_text_draw_state.drop_shadow_tint))
		goto done;
	do
	{
		long first = iterator.index;
		long justification = iterator.justification;
		box2f line_bounds = { (real)bounds->left, (real)bounds->right, (real)bounds->top, (real)bounds->bottom };
		if (g_text_draw_state.tab_stop_count > 0)
		{
			if ((short)tab != 0)
				line_bounds.x0 = g_text_draw_state.tab_stops[(short)tab - 1] * scale;
			else
			{
				if ((short)line != 0)
					line_bounds.x0 += g_text_draw_state.hanging_indent * scale;
				else
					line_bounds.x0 += g_text_draw_state.first_line_indent * scale;
			}
			if ((short)tab < g_text_draw_state.tab_stop_count)
				line_bounds.x1 = g_text_draw_state.tab_stops[(short)tab] * scale;
		}
		else
		{
			if ((short)line != 0)
				line_bounds.x0 += g_text_draw_state.hanging_indent * scale;
			else
				line_bounds.x0 += g_text_draw_state.first_line_indent * scale;
		}
		s_font_header *header = iterator.active_font;
		position.x = *(short *)header->horizontal_inset * scale + line_bounds.x0;
		long height = header->descending_height + line_gap;
		height += header->leading_height;
		long ascent = header->ascending_height;
		height += ascent;
		position.y = (ascent + height * ((short)wrapped_line + (short)line)) * scale + line_bounds.y0;
		s_text_line_measurement measured = text_measure_line(&iterator, &position, &line_bounds, scale);
		header = iterator.active_font;
		switch (justification)
		{
		case 1:
			position.x = line_bounds.x1 - line_bounds.x0 + line_bounds.x0 - measured.width - *(short *)header->horizontal_inset;
			break;
		case 2:
			position.x = (line_bounds.x1 - line_bounds.x0 - measured.width) * 0.5f + line_bounds.x0;
			break;
		}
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
			text_layout_line_characters(&line_bounds, clipping, (short)first, callback, &position, iterator.color, iterator.shadow_tint, text, (short)measured.index, scale);
		}
		iterator.index = (short)measured.index;
		switch (iterator.token)
		{
		case _text_token_character:
			wrapped_line++;
			if ((short)wrapped_line > (short)maximum_lines)
				maximum_lines = wrapped_line;
			break;
		case _text_token_tab:
			if ((short)tab < g_text_draw_state.tab_stop_count)
			{
				tab++;
				wrapped_line = 0;
			}
			break;
		case _text_token_newline:
			tab = 0;
			line += maximum_lines + 1;
			maximum_lines = 0;
			wrapped_line = 0;
			break;
		case _text_token_justification:
			wrapped_line = 0;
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

// Measures a string laid out in a rectangle, as text_measure_characters does: a gets the ink bounds and b the
// place where the text ends. Only the first 0x7ff characters count.
// @retail 0x13e9c0
void text_measure_string(word const *text, short_rectangle2d const *bounds, short_rectangle2d *a, short_rectangle2d *b, real scale)
{
	dword characters[0x800];
	unicode_string_to_characters(0x800, text, characters);
	text_measure_characters(bounds, a, b, characters, scale);
}
