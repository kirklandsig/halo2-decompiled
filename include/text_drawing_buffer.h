/* The cells of the scoreboard (src/game_engine_scoreboard.cpp), each a rectangle with a background and a
   text, and the buffer for formatting the texts. The functions are in src/frustum_projection.cpp. */

#ifndef TEXT_DRAWING_BUFFER_H
#define TEXT_DRAWING_BUFFER_H

#include "base_definitions.h"
#include "real_math_types.h"

#include "camera_storage.h"

// Defines a cell with room for the given number of characters. color_a is the color of the background and
// color_b that of the text. flag chooses the justification of the text.
#define TEXT_WIDGET(name, count) \
struct name \
{ \
	short_rectangle2d bounds; \
	byte flag; \
	byte unknown09; \
	short_rectangle2d text_bounds; \
	color4f color_a; \
	color4f color_b; \
	byte icon_player_index[4]; \
	word text[count]; \
	byte valid; \
\
	void initialize(const short_rectangle2d *rectangle, const color4f *color_a, const color4f *color_b, const word *text, long text_length, bool flag); \
}

enum
{
	k_scoreboard_value_capacity = 6,
	k_scoreboard_label_capacity = 20,
	k_scoreboard_connection_capacity = 2,
	k_scoreboard_title_capacity = 80
};

TEXT_WIDGET(s_text_widget_a, k_scoreboard_value_capacity);
TEXT_WIDGET(s_text_widget_b, k_scoreboard_label_capacity);
TEXT_WIDGET(s_text_widget_c, k_scoreboard_connection_capacity);
TEXT_WIDGET(s_text_widget_d, k_scoreboard_title_capacity);

struct s_text_buffer
{
	word text[0x50];
};

s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...);

#endif
