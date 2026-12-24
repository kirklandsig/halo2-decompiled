// @flags /O1 /arch:SSE /Gr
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

// Selects the overlay image and draws the screen effect on a three-by-three grid around the widget anchor.
// @retail 0x22b8e2
void new_hud_draw_overlay_widget(s_new_hud_overlay_widget const *arg_0, long arg_1, color4f const *arg_2)
{
	long local_0 = new_hud_get_layout_size(arg_0->anchor_mode);
	long local_1;
	point2f local_4;
	long local_2;
	switch (local_0)
	{
	case 0: local_1 = arg_0->full_screen_effect_index; break;
	case 1: local_1 = arg_0->half_screen_effect_index; break;
	case 2: local_1 = arg_0->quarter_screen_effect_index; break;
	default: return;
	}
	if (local_1 == NONE)
		return;
	local_2 = NONE;
	long local_3 = 0;
	switch (local_0)
	{
	case 0: local_3 = arg_0->sequences[0]; break;
	case 1: local_3 = arg_0->sequences[1]; break;
	case 2: local_3 = arg_0->sequences[2]; break;
	}
	if (arg_0->bitmap_tag_index != NONE)
	{
		s_bitmap_sequence_tag_view const *tag = (s_bitmap_sequence_tag_view const *)g_tag_instances[arg_0->bitmap_tag_index & 0xffff].bytes;
		if (local_3 >= 0 && local_3 < tag->sequence_count)
		{
			s_bitmap_sequence const *sequence = &tag->sequences[local_3];
			if (sequence->sprite_count > 0)
			{
				long index = 0;
				if (sequence->sprite_count > 1 && new_hud_is_alternate_style(arg_1))
					index = 1;
				local_2 = sequence->sprites[index].bitmap_index;
			}
			else if (sequence->bitmap_count > 0)
			{
				long index = 0;
				if (sequence->bitmap_count > 1 && new_hud_is_alternate_style(arg_1))
					index = 1;
				local_2 = sequence->first_bitmap + index;
			}
		}
		else if (local_3 == 0 && tag->sequence_count == 0 && tag->bitmap_count > 0)
			local_2 = 0;
	}
	new_hud_get_anchor_position(arg_0->anchor_mode, &local_4);
	switch (local_0)
	{
	case 0: local_4.x += arg_0->anchor_offsets[0]; local_4.y += arg_0->anchor_offsets[1]; break;
	case 1: local_4.x += arg_0->anchor_offsets[2]; local_4.y += arg_0->anchor_offsets[3]; break;
	case 2: local_4.x += arg_0->anchor_offsets[4]; local_4.y += arg_0->anchor_offsets[5]; break;
	}
	real local_15 = 0.5f / (g_render_view_storage.camera.right - g_render_view_storage.camera.left);
	real local_16 = 0.5f / (g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
	real local_11 = (real)g_render_view_storage.camera.left;
	real local_13 = (real)g_render_view_storage.camera.right;
	real local_21[9][4];
	local_21[5][0] = local_21[2][0] = local_13;
	real local_14 = (real)g_render_view_storage.camera.bottom;
	local_21[8][0] = local_13;
	local_21[0][0] = local_11;
	real local_12 = (real)g_render_view_storage.camera.top;
	local_21[6][0] = local_21[3][0] = local_11;
	local_21[7][0] = local_21[4][0] = local_21[1][0] = local_4.x;
	local_21[8][1] = local_21[7][1] = local_21[6][1] = local_14;
	local_21[2][1] = local_21[1][1] = local_21[0][1] = local_12;
	local_21[5][1] = local_21[4][1] = local_21[3][1] = local_4.y;
	real local_17 = 1.0f - (local_4.x - local_11) * local_15;
	real local_19 = 1.0f - (local_4.y - local_12) * local_16;
	real local_18 = 1.0f - (local_13 - local_4.x) * local_15;
	real local_20 = 1.0f - (local_14 - local_4.y) * local_16;
	local_21[0][2] = local_17;
	local_21[0][3] = local_19;
	local_21[1][2] = 1.0f;
	local_21[1][3] = local_19;
	local_21[2][2] = local_18;
	local_21[2][3] = local_19;
	local_21[3][2] = local_17;
	local_21[3][3] = 1.0f;
	local_21[4][2] = 1.0f;
	local_21[4][3] = 1.0f;
	local_21[5][2] = local_18;
	local_21[5][3] = 1.0f;
	local_21[6][2] = local_17;
	local_21[6][3] = local_20;
	local_21[7][2] = 1.0f;
	local_21[7][3] = local_20;
	local_21[8][2] = local_18;
	local_21[8][3] = local_20;
	g_interface_draw_inputs.bitmap_tag = arg_0->bitmap_tag_index;
	g_interface_draw_inputs.bitmap_index = local_2;
	g_interface_draw_inputs.color = *arg_2;
	screen_effect_draw(local_1, (real const *)arg_2, 3, 3, (s_filter_vector const *)local_21);
}
