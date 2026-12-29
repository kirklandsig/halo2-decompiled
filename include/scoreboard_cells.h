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

/* The first character of a cell with a player's icon chooses the icon. */
enum
{
	_score_icon_player = 0,
	_score_icon_dead = 1,
	_score_icon_none = 2
};

/* A cell of the scoreboard. Each row has one per column. The four kinds differ only in how many characters they hold.
   initialize marks the cell valid and copies at most copy_limit - 1 characters. The limit runs from 1 through the
   cell's capacity, including the terminator.
   The cells with a player's icon and with the connection reuse text[0] for the icon choice and the number of bars. */
#define SCOREBOARD_CELL(name, count) \
struct name \
{ \
	short_rectangle2d bounds; \
	byte centered; \
	byte unknown09; \
	short_rectangle2d text_bounds; \
	color4f background_color; \
	color4f text_color; \
	byte icon_player_index[sizeof(long)]; /* one long stored as four bytes, the index of the player whose icon is drawn */ \
	word text[count]; \
	byte valid; \
\
	void initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, \
		const word *text, long copy_limit, bool centered); \
}

SCOREBOARD_CELL(s_scoreboard_value_cell, k_scoreboard_value_capacity); /* a place, a score or a player's icon */
SCOREBOARD_CELL(s_scoreboard_label_cell, k_scoreboard_label_capacity); /* a name or the heading of a column */
SCOREBOARD_CELL(s_scoreboard_connection_cell, k_scoreboard_connection_capacity);
SCOREBOARD_CELL(s_scoreboard_title_cell, k_scoreboard_title_capacity); /* the line above the table */

/* Scratch space in which the scoreboard formats a player's or team's place or its number of rounds won. */
struct s_text_buffer
{
	word text[k_scoreboard_title_capacity];
};

/* Formats a wide string into buffer, truncating to 79 characters plus a terminator, and returns buffer. */
s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...);

extern color4f *g_color_argb_red;
extern color4f *g_color_argb_green;

/* Draws a player's icon in the colors of icon_player_index and with the opacity of the cell's text. The first
   character chooses the icon, _score_icon_player or _score_icon_dead. Other values draw nothing. */
void __fastcall score_row_draw_icon(s_scoreboard_value_cell const *cell);

/* Draws the quality of a connection as a stack of 1 to 6 bars, the number in the cell's first character. One bar is
   red, two or three are yellow, and four or more are green. */
void __fastcall connection_cell_draw(s_scoreboard_connection_cell const *cell);

#endif
