/* The cells of the scoreboard (src/game_engine_scoreboard.cpp), each a rectangle with a background and a
   text, and the buffer for formatting the texts. The functions are in src/frustum_projection.cpp. */

#ifndef TEXT_DRAWING_BUFFER_H
#define TEXT_DRAWING_BUFFER_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_short_rectangle
{
	short top;
	short left;
	short bottom;
	short right;
};

// Defines a cell with room for the given number of characters. color_a is the color of the background and
// color_b that of the text. flag chooses the justification of the text.
#define TEXT_WIDGET(name, count) \
struct name \
{ \
	s_short_rectangle bounds; \
	byte flag; \
	byte unknown09; \
	s_short_rectangle text_bounds; \
	color4f color_a; \
	color4f color_b; \
	byte icon_player_index[4]; \
	word text[count]; \
	byte valid; \
\
	void initialize(const s_short_rectangle *rectangle, const color4f *color_a, const color4f *color_b, const word *text, long text_length, bool flag); \
}

TEXT_WIDGET(s_text_widget_a, 6);
TEXT_WIDGET(s_text_widget_b, 20);
TEXT_WIDGET(s_text_widget_c, 2);
TEXT_WIDGET(s_text_widget_d, 80);

struct s_text_buffer
{
	word text[0x50];
};

s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...);

#endif
