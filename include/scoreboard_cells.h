/* Scoreboard cells hold a background, a text rectangle and space for a value, label, connection icon or title. */

#ifndef SCOREBOARD_CELLS_H
#define SCOREBOARD_CELLS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "camera_storage.h"


enum
{
	k_scoreboard_value_capacity = 6,
	k_scoreboard_label_capacity = 20,
	k_scoreboard_connection_capacity = 2,
	k_scoreboard_title_capacity = 80
};

/* Each scoreboard row has one cell per column. initialize marks the cell valid and copies at most
   copy_limit - 1 characters. Pass a limit from 1 through the cell's capacity, including the terminator.
   The player icon and connection cells reuse text[0] for the icon choice and the number of bars. */
#define TEXT_WIDGET(name, count) \
struct name \
{ \
	short_rectangle2d bounds; \
	byte centered; \
	byte unknown09; \
	short_rectangle2d text_bounds; \
	color4f background_color; \
	color4f text_color; \
	byte icon_player_index[sizeof(long)]; /* player whose icon the scoreboard draws */ \
	word text[count]; \
	byte valid; \
\
	void initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, \
		const word *text, long copy_limit, bool centered); \
}

TEXT_WIDGET(s_text_widget_a, k_scoreboard_value_capacity);
TEXT_WIDGET(s_text_widget_b, k_scoreboard_label_capacity);
TEXT_WIDGET(s_text_widget_c, k_scoreboard_connection_capacity);
TEXT_WIDGET(s_text_widget_d, k_scoreboard_title_capacity);

/* Scratch space for formatting scores and positions. */
struct s_text_buffer
{
	word text[k_scoreboard_title_capacity];
};

/* Return buffer with up to 79 characters and a terminator. */
s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...);

extern color4f *g_color_argb_red;
extern color4f *g_color_argb_green;

/* The first character is an icon code, 0 for a player and 1 for a death. Other codes draw nothing.
   Uses the colors of icon_player_index and the widget's opacity. */
void __fastcall score_row_draw_icon(s_text_widget_a const *widget);

/* Clamps the first character to 1 through 6 bars. One bar is red, two or three are yellow,
   and four or more are green. */
void __fastcall connection_widget_draw(s_text_widget_c const *widget);

#endif
