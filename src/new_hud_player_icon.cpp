// @flags /O1 /arch:SSE /Gr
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

// Sets the player colors and opacity and draws the full icon bitmap inside the supplied rectangle.
// @retail 0x22bbca
void new_hud_draw_player_icon(s_bitmap_quad_bounds const *arg_0, long arg_1, long arg_2, long arg_3,
	long arg_4, real arg_5)
{
	point2f local_0[4];
	real local_1[4];
	(void)&arg_1; (void)&arg_2; (void)&arg_3; (void)&arg_4;
	if (arg_1 != NONE && arg_2 != NONE && arg_4 != NONE && arg_5 > 0.0f)
	{
		local_1[0] = 0.0f;
		local_1[1] = 1.0f;
		local_1[2] = 0.0f;
		local_1[3] = 1.0f;
		for (long local_2 = 0; local_2 < 4; ++local_2)
		{
			bool local_3 = local_2 > 1;
			bool local_4 = local_2 == 1 || local_2 == 2;
			point2f_set(&local_0[local_2], local_4 ? (real)arg_0->right : (real)arg_0->left,
				local_3 ? (real)arg_0->bottom : (real)arg_0->top);
		}
		g_interface_draw_inputs.icon_blue = arg_5;
		g_interface_draw_inputs.marker_color = *g_color_rgb_red;
		g_interface_draw_inputs.field_18 = 0.0f;
		g_interface_draw_inputs.icon_opacity = arg_5;
		new_hud_set_colored_player(arg_4);
		interface_render_textured_widget((s_widget_quad const *)local_0,
			(s_float_rect const *)local_1, arg_2, arg_3, arg_1);
	}
}
