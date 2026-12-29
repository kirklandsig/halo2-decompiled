// @flags /O1 /arch:SSE /Gr
/* Draws the overlay widgets of the hud: screen effects that cover the whole view and are centered on an
   anchor moved by the layout's offset. */

#include "hud_widgets.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_sequences.h"
#include "tag_links.h"
#include "new_hud_overlay_drawing.h"
#include "new_hud_state_and_layouts.h"
#include "new_hud_player_style.h"
#include "new_hud_anchors.h"
#include "render_device.h"

/* The points of the grid that covers the view, in each direction. */
enum { k_overlay_grid_size = 3 };

/* The four numbers of a grid point: its place on the screen in pixels and its texture coordinate. They are the fields
   x, y, z and w of s_filter_vector, the vertex that screen_effect_draw takes (render_device.cpp). */
enum
{
	_overlay_point_x,
	_overlay_point_y,
	_overlay_point_u,
	_overlay_point_v,

	k_overlay_point_component_count
};

// Draws the screen effect of an overlay widget for the current layout size, with the image of the player's
// hud style. The effect covers the view with a grid of three by three points, centered on the widget's
// anchor plus the layout's offset. Each point has a screen position and a texture coordinate, 1 at the middle
// and less towards the edges when the middle lies inside the view.
// widget_inputs holds the four numbers that the widget selects (e_hud_widget_input), not a color. The effect
// takes them as its weights.
// @retail 0x22b8e2
void new_hud_draw_overlay_widget(s_new_hud_overlay_widget const *widget, long local_player_index,
	color4f const *widget_inputs)
{
	long layout_size = new_hud_get_layout_size(widget->anchor);
	long effect_index;
	point2f anchor;
	long selected_bitmap;
	switch (layout_size)
	{
	case _hud_layout_full_screen:
		effect_index = widget->full_screen_effect_index;
		break;
	case _hud_layout_half_screen:
		effect_index = widget->half_screen_effect_index;
		break;
	case _hud_layout_quarter_screen:
		effect_index = widget->quarter_screen_effect_index;
		break;
	default:
		return;
	}
	if (effect_index == NONE)
	{
		return;
	}

	/* The image: the first of its sequence, or the second for the second hud style if available. */
	selected_bitmap = NONE;
	long sequence_index = 0;
	switch (layout_size)
	{
	case _hud_layout_full_screen:
		sequence_index = widget->sequences[_hud_layout_full_screen];
		break;
	case _hud_layout_half_screen:
		sequence_index = widget->sequences[_hud_layout_half_screen];
		break;
	case _hud_layout_quarter_screen:
		sequence_index = widget->sequences[_hud_layout_quarter_screen];
		break;
	}
	if (widget->bitmap_tag_index != NONE)
	{
		s_bitmap_tag const *tag = (s_bitmap_tag const *)g_tag_instances[widget->bitmap_tag_index & k_tag_index_mask].bytes;
		if (sequence_index >= 0 && sequence_index < tag->sequence_count)
		{
			s_bitmap_sequence const *sequence = &tag->sequences[sequence_index];
			if (sequence->sprite_count > 0)
			{
				long index = 0;
				if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
				{
					index = 1;
				}
				selected_bitmap = sequence->sprites[index].bitmap_index;
			}
			else if (sequence->bitmap_count > 0)
			{
				long index = 0;
				if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
				{
					index = 1;
				}
				selected_bitmap = sequence->first_bitmap + index;
			}
		}
		else if (sequence_index == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
		{
			selected_bitmap = 0;
		}
	}

	/* The middle point of the grid. */
	new_hud_get_anchor_position(widget->anchor, &anchor);
	switch (layout_size)
	{
	case _hud_layout_full_screen:
		anchor.x += widget->full_x;
		anchor.y += widget->full_y;
		break;
	case _hud_layout_half_screen:
		anchor.x += widget->half_x;
		anchor.y += widget->half_y;
		break;
	case _hud_layout_quarter_screen:
		anchor.x += widget->quarter_x;
		anchor.y += widget->quarter_y;
		break;
	}

	/* The nine points form three rows numbered 0 to 2, 3 to 5 and 6 to 8. The middle column and middle row
	   follow the offset anchor, which can lie outside the view.
	   The order of the assignments is the original's. */
	real horizontal_scale = 0.5f / (g_render_view_storage.camera.right - g_render_view_storage.camera.left);
	real vertical_scale = 0.5f / (g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
	real left_edge = (real)g_render_view_storage.camera.left;
	real right_edge = (real)g_render_view_storage.camera.right;
	real grid[k_overlay_grid_size * k_overlay_grid_size][k_overlay_point_component_count];
	grid[5][_overlay_point_x] = grid[2][_overlay_point_x] = right_edge;
	real bottom_edge = (real)g_render_view_storage.camera.bottom;
	grid[8][_overlay_point_x] = right_edge;
	grid[0][_overlay_point_x] = left_edge;
	real top_edge = (real)g_render_view_storage.camera.top;
	grid[6][_overlay_point_x] = grid[3][_overlay_point_x] = left_edge;
	grid[7][_overlay_point_x] = grid[4][_overlay_point_x] = grid[1][_overlay_point_x] = anchor.x;
	grid[8][_overlay_point_y] = grid[7][_overlay_point_y] = grid[6][_overlay_point_y] = bottom_edge;
	grid[2][_overlay_point_y] = grid[1][_overlay_point_y] = grid[0][_overlay_point_y] = top_edge;
	grid[5][_overlay_point_y] = grid[4][_overlay_point_y] = grid[3][_overlay_point_y] = anchor.y;
	real left_coordinate = 1.0f - (anchor.x - left_edge) * horizontal_scale;
	real top_coordinate = 1.0f - (anchor.y - top_edge) * vertical_scale;
	real right_coordinate = 1.0f - (right_edge - anchor.x) * horizontal_scale;
	real bottom_coordinate = 1.0f - (bottom_edge - anchor.y) * vertical_scale;
	grid[0][_overlay_point_u] = left_coordinate;
	grid[0][_overlay_point_v] = top_coordinate;
	grid[1][_overlay_point_u] = 1.0f;
	grid[1][_overlay_point_v] = top_coordinate;
	grid[2][_overlay_point_u] = right_coordinate;
	grid[2][_overlay_point_v] = top_coordinate;
	grid[3][_overlay_point_u] = left_coordinate;
	grid[3][_overlay_point_v] = 1.0f;
	grid[4][_overlay_point_u] = 1.0f;
	grid[4][_overlay_point_v] = 1.0f;
	grid[5][_overlay_point_u] = right_coordinate;
	grid[5][_overlay_point_v] = 1.0f;
	grid[6][_overlay_point_u] = left_coordinate;
	grid[6][_overlay_point_v] = bottom_coordinate;
	grid[7][_overlay_point_u] = 1.0f;
	grid[7][_overlay_point_v] = bottom_coordinate;
	grid[8][_overlay_point_u] = right_coordinate;
	grid[8][_overlay_point_v] = bottom_coordinate;

	g_interface_draw_inputs.bitmap_tag = widget->bitmap_tag_index;
	g_interface_draw_inputs.bitmap_index = selected_bitmap;
	g_interface_draw_inputs.packed_widget_inputs = *widget_inputs;
	screen_effect_draw(effect_index, (real const *)widget_inputs, k_overlay_grid_size, k_overlay_grid_size,
		(s_filter_vector const *)grid);
}
