// @flags /O1 /arch:SSE /Gr
/* Draws a bitmap in the colors of a player, for the player icons of the score rows. */

#include "base_definitions.h"
#include "real_math_types.h"

struct s_widget_quad;
struct s_float_rect;
struct s_shader_player_values;
extern s_shader_player_values g_interface_draw_inputs;
extern color3f *g_color_rgb_red;
void new_hud_set_colored_player(long);
void interface_render_textured_widget(s_widget_quad const *, s_float_rect const *, long, long, long);

struct s_bitmap_quad_bounds
{
	short top, left, bottom, right;
};

struct s_shader_player_values
{
	color3f marker_color;
	byte field_c[0xc];
	real field_18, icon_opacity;
	byte field_20[0x1c];
	real icon_blue;
	byte field_40[0x40];
};

inline void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

// Draws a whole bitmap inside a rectangle of the screen, in the colors of a player. Draws nothing when a tag
// or the player is missing or the opacity is zero or less.
// @retail 0x22bbca
void new_hud_draw_player_icon(s_bitmap_quad_bounds const *bounds, long shader_index, long bitmap_tag_index, long bitmap_index,
	long player_index, real opacity)
{
	point2f corners[4];
	real texture_bounds[4];
	/* Written this way to match the original's code. */
	(void)&shader_index; (void)&bitmap_tag_index; (void)&bitmap_index; (void)&player_index;
	if (shader_index != NONE && bitmap_tag_index != NONE && player_index != NONE && opacity > 0.0f)
	{
		texture_bounds[0] = 0.0f;
		texture_bounds[1] = 1.0f;
		texture_bounds[2] = 0.0f;
		texture_bounds[3] = 1.0f;
		for (long corner_index = 0; corner_index < 4; ++corner_index)
		{
			bool is_bottom = corner_index > 1;
			bool is_right = corner_index == 1 || corner_index == 2;
			point2f_set(&corners[corner_index], is_right ? (real)bounds->right : (real)bounds->left,
				is_bottom ? (real)bounds->bottom : (real)bounds->top);
		}
		g_interface_draw_inputs.icon_blue = opacity;
		g_interface_draw_inputs.marker_color = *g_color_rgb_red;
		g_interface_draw_inputs.field_18 = 0.0f;
		g_interface_draw_inputs.icon_opacity = opacity;
		new_hud_set_colored_player(player_index);
		interface_render_textured_widget((s_widget_quad const *)corners,
			(s_float_rect const *)texture_bounds, bitmap_tag_index, bitmap_index, shader_index);
	}
}
