// @flags /O2 /arch:SSE /Gr
/* The cells of the scoreboard: their setup with bounds, colors and text, the icon of a player, and the bars that show
   the quality of a connection. game_engine_scoreboard.cpp lays the cells out. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "unicode_characters.h"
#include <string.h>
#include <stdarg.h>
#include <wchar.h>
#include "multiplayer_starting_weapons.h"
#include "scoreboard_cells.h"
#include "new_hud_player_icon.h"
#include "box3f_points_and_edges.h"
#include "shader_external_vector.h"
#include "render_device.h"

enum
{
	k_text_buffer_maximum_length = k_scoreboard_title_capacity - 1,
	k_connection_minimum_bars = 1,
	k_connection_fair_bars = 2,
	k_connection_good_bars = 4,
	k_connection_maximum_bars = 6
};

#define k_cell_text_horizontal_margin 2
#define k_connection_border_inset 1
#define k_connection_field_top_offset 0x12
#define k_connection_first_bar_top_offset 3
#define k_connection_bar_step 3

/* Gives the icon shader or bitmap index, definition->data->field.tag_index in the multiplayer globals.
   The byte offset stands to match the original's code. */
#define SCOREBOARD_ICON_TAG(runtime_globals, field) \
	(*(long *)((runtime_globals) + (long)offsetof(s_multiplayer_globals_data, field.tag_index)))

// Draws the icon in a scoreboard row with the opacity of the cell's text, in the colors of icon_player_index.
// text[0] holds a code for the icon. _score_icon_player and _score_icon_dead each select a shader and bitmap from
// the multiplayer globals. Other codes draw nothing. The cell stores icon_player_index as the four bytes of a long.
// The cell's bounds are relative to the camera's rectangle.
// @retail 0x163400
void score_row_draw_icon(s_scoreboard_value_cell const *cell)
{
	if (g_globals_tag && g_globals_tag->multiplayer_globals_tag_index != NONE && cell->valid)
	{
		// Both rectangles store top, left, bottom and right as shorts. A copy of each alone changes the code.
		s_bitmap_quad_bounds bounds = *(s_bitmap_quad_bounds const *)&cell->bounds;
		s_multiplayer_globals *definition = (s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
		byte *runtime_globals = (byte *)definition->data;
		bounds.left += g_render_view_storage.camera.left;
		bounds.right += g_render_view_storage.camera.left;
		bounds.top += g_render_view_storage.camera.top;
		bounds.bottom += g_render_view_storage.camera.top;
		// The cell stores the player index as four bytes. The icon takes it as one long.
		if (cell->text[0] == _score_icon_player)
			new_hud_draw_player_icon(&bounds, SCOREBOARD_ICON_TAG(runtime_globals, player_icon_shader),
				SCOREBOARD_ICON_TAG(runtime_globals, player_icon_bitmap), 0, *(long *)cell->icon_player_index, cell->text_color.alpha);
		else if (cell->text[0] == _score_icon_dead)
			new_hud_draw_player_icon(&bounds, SCOREBOARD_ICON_TAG(runtime_globals, dead_icon_shader),
				SCOREBOARD_ICON_TAG(runtime_globals, dead_icon_bitmap), 0, *(long *)cell->icon_player_index, cell->text_color.alpha);
	}
}

// Formats up to 79 characters of wide text, terminates it and returns the buffer.
// @retail 0x163110
s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnwprintf((wchar_t *)buffer->text, k_text_buffer_maximum_length, (const wchar_t *)format, arguments);
	buffer->text[k_text_buffer_maximum_length] = 0;
	return buffer;
}

// Sets up a scoreboard cell with its bounds, background and text colors, text and alignment.
// Leaves a one-pixel gap between adjacent cells on the right and bottom.
// The kinds of cell differ only in their text capacity. The copy limit includes the terminating zero.
// Text is left-aligned unless centered is set.
// @retail 0x163140
void s_scoreboard_value_cell::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_cell_text_horizontal_margin;
	text_bounds.right -= k_cell_text_horizontal_margin;
	valid = 1;
}

// Sets up a label cell for a team name, a player name or a column heading.
// @retail 0x1631f0
void s_scoreboard_label_cell::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_cell_text_horizontal_margin;
	text_bounds.right -= k_cell_text_horizontal_margin;
	valid = 1;
}

// Sets up the connection cell whose first character gives the number of bars.
// @retail 0x1632a0
void s_scoreboard_connection_cell::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_cell_text_horizontal_margin;
	text_bounds.right -= k_cell_text_horizontal_margin;
	valid = 1;
}

// Sets up the title cell above the table.
// @retail 0x163350
void s_scoreboard_title_cell::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_cell_text_horizontal_margin;
	text_bounds.right -= k_cell_text_horizontal_margin;
	valid = 1;
}

color4f *g_color_argb_red = (color4f *)&g_color_opaque_red;
color4f *g_color_argb_green = (color4f *)&g_color_opaque_green;
color4f *g_color_argb_yellow = (color4f *)&g_color_opaque_yellow;

/* Draws the quality of a player's connection as 1 to 6 bars on a black field. The first character of the
   cell's text is the number of bars: from 4 on they are green, 2 and 3 are yellow and 1 is red. */
// @retail 0x1634d0
void connection_cell_draw(s_scoreboard_connection_cell const *cell)
{
	if (cell->valid)
	{
		long bar_count;
		color4f color;
		short_rectangle2d bounds;
		color4f const *bar_color;
		long i;

		if (cell->text[0] < k_connection_minimum_bars)
		{
			bar_count = k_connection_minimum_bars;
		}
		else if (cell->text[0] > k_connection_maximum_bars)
		{
			bar_count = k_connection_maximum_bars;
		}
		else
		{
			bar_count = cell->text[0];
		}
		// The black background fades with the scoreboard text.
		// g_color_argb_black points at another type, s_default_color_view, with the same four components as a color4f.
		color = *(color4f *)g_color_argb_black;
		bounds.left = cell->bounds.left + k_connection_border_inset;
		bounds.right = cell->bounds.right - k_connection_border_inset;
		color.alpha = cell->text_color.alpha;
		bounds.top = cell->bounds.bottom - k_connection_field_top_offset;
		bounds.bottom = cell->bounds.bottom - k_connection_border_inset;
		solid_rectangle_draw(&bounds, &color);

		bounds.left = cell->bounds.left + k_connection_border_inset;
		bounds.right = cell->bounds.right - k_connection_border_inset;
		bounds.top = cell->bounds.bottom - k_connection_first_bar_top_offset;
		bounds.bottom = cell->bounds.bottom - k_connection_border_inset;
		// Connection quality sets one color for the whole stack.
		if (bar_count >= k_connection_good_bars)
		{
			color = *g_color_argb_green;
		}
		else if (bar_count >= k_connection_fair_bars)
		{
			color = *g_color_argb_yellow;
		}
		else
		{
			color = *g_color_argb_red;
		}
		color.alpha = cell->text_color.alpha;
		// Stack the bars from the bottom with one pixel between them.
		for (i = bar_count; i > 0; i--)
		{
			solid_rectangle_draw(&bounds, &color);
			bounds.top -= k_connection_bar_step;
			bounds.bottom -= k_connection_bar_step;
		}
	}
}
