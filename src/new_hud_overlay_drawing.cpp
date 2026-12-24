// @flags /O1 /arch:SSE /Gr
/* Draws the overlay widgets of the hud: screen effects that cover the whole view and are centered on an
   anchor. */

#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitmap_sequences.h"

struct s_shader_player_values
{
	byte field_0[0x28];
	long bitmap_tag, bitmap_index;
	color4f color;
	byte field_40[0x40];
};
extern s_shader_player_values g_interface_draw_inputs;
struct s_filter_vector;

struct s_new_hud_overlay_widget
{
	byte field_0[0x1c];
	word anchor_mode;
	byte field_1e[6];
	long bitmap_tag_index;
	byte field_28[4];
	long full_screen_effect_index;
	byte field_30[4];
	long half_screen_effect_index;
	byte field_38[4];
	long quarter_screen_effect_index;
	signed char sequences[3];
	byte field_43;
	short anchor_offsets[6];
};

long new_hud_get_layout_size(long);
bool new_hud_is_alternate_style(long);
void new_hud_get_anchor_position(long, point2f *);
void screen_effect_draw(long, real const *, long, long, s_filter_vector const *);

// Draws the screen effect of an overlay widget for the current layout size, with the image of the player's
// hud style. The effect covers the view with a grid of three by three points; the middle one is the widget's
// anchor. Each point is a screen position and a texture coordinate: 1 at the anchor, less towards the edges.
// @retail 0x22b8e2
void new_hud_draw_overlay_widget(s_new_hud_overlay_widget const *widget, long local_player_index, color4f const *widget_inputs)
{
	long layout_size = new_hud_get_layout_size(widget->anchor_mode);
	long effect_index;
	point2f anchor;
	long selected_bitmap;
	switch (layout_size)
	{
	case 0: effect_index = widget->full_screen_effect_index; break;
	case 1: effect_index = widget->half_screen_effect_index; break;
	case 2: effect_index = widget->quarter_screen_effect_index; break;
	default: return;
	}
	if (effect_index == NONE)
		return;
	selected_bitmap = NONE;
	long sequence_index = 0;
	switch (layout_size)
	{
	case 0: sequence_index = widget->sequences[0]; break;
	case 1: sequence_index = widget->sequences[1]; break;
	case 2: sequence_index = widget->sequences[2]; break;
	}
	if (widget->bitmap_tag_index != NONE)
	{
		s_bitmap_sequence_tag_view const *tag = (s_bitmap_sequence_tag_view const *)g_tag_instances[widget->bitmap_tag_index & 0xffff].bytes;
		if (sequence_index >= 0 && sequence_index < tag->sequence_count)
		{
			s_bitmap_sequence const *sequence = &tag->sequences[sequence_index];
			if (sequence->sprite_count > 0)
			{
				long index = 0;
				if (sequence->sprite_count > 1 && new_hud_is_alternate_style(local_player_index))
					index = 1;
				selected_bitmap = sequence->sprites[index].bitmap_index;
			}
			else if (sequence->bitmap_count > 0)
			{
				long index = 0;
				if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(local_player_index))
					index = 1;
				selected_bitmap = sequence->first_bitmap + index;
			}
		}
		else if (sequence_index == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
			selected_bitmap = 0;
	}
	new_hud_get_anchor_position(widget->anchor_mode, &anchor);
	switch (layout_size)
	{
	case 0: anchor.x += widget->anchor_offsets[0]; anchor.y += widget->anchor_offsets[1]; break;
	case 1: anchor.x += widget->anchor_offsets[2]; anchor.y += widget->anchor_offsets[3]; break;
	case 2: anchor.x += widget->anchor_offsets[4]; anchor.y += widget->anchor_offsets[5]; break;
	}
	real horizontal_scale = 0.5f / (g_render_view_storage.camera.right - g_render_view_storage.camera.left);
	real vertical_scale = 0.5f / (g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
	real left_edge = (real)g_render_view_storage.camera.left;
	real right_edge = (real)g_render_view_storage.camera.right;
	real grid[9][4];
	grid[5][0] = grid[2][0] = right_edge;
	real bottom_edge = (real)g_render_view_storage.camera.bottom;
	grid[8][0] = right_edge;
	grid[0][0] = left_edge;
	real top_edge = (real)g_render_view_storage.camera.top;
	grid[6][0] = grid[3][0] = left_edge;
	grid[7][0] = grid[4][0] = grid[1][0] = anchor.x;
	grid[8][1] = grid[7][1] = grid[6][1] = bottom_edge;
	grid[2][1] = grid[1][1] = grid[0][1] = top_edge;
	grid[5][1] = grid[4][1] = grid[3][1] = anchor.y;
	real left_coordinate = 1.0f - (anchor.x - left_edge) * horizontal_scale;
	real top_coordinate = 1.0f - (anchor.y - top_edge) * vertical_scale;
	real right_coordinate = 1.0f - (right_edge - anchor.x) * horizontal_scale;
	real bottom_coordinate = 1.0f - (bottom_edge - anchor.y) * vertical_scale;
	grid[0][2] = left_coordinate;
	grid[0][3] = top_coordinate;
	grid[1][2] = 1.0f;
	grid[1][3] = top_coordinate;
	grid[2][2] = right_coordinate;
	grid[2][3] = top_coordinate;
	grid[3][2] = left_coordinate;
	grid[3][3] = 1.0f;
	grid[4][2] = 1.0f;
	grid[4][3] = 1.0f;
	grid[5][2] = right_coordinate;
	grid[5][3] = 1.0f;
	grid[6][2] = left_coordinate;
	grid[6][3] = bottom_coordinate;
	grid[7][2] = 1.0f;
	grid[7][3] = bottom_coordinate;
	grid[8][2] = right_coordinate;
	grid[8][3] = bottom_coordinate;
	g_interface_draw_inputs.bitmap_tag = widget->bitmap_tag_index;
	g_interface_draw_inputs.bitmap_index = selected_bitmap;
	g_interface_draw_inputs.color = *widget_inputs;
	screen_effect_draw(effect_index, (real const *)widget_inputs, 3, 3, (s_filter_vector const *)grid);
}
