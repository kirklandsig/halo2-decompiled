// @flags /O1 /arch:SSE /Gr
// Player icons in the score rows.

#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "player_hud_markers.h"
#include "new_hud_state_and_layouts.h"
#include "interface_bitmap_quad.h"

enum
{
	k_player_icon_opacity_input = 3
};

struct s_bitmap_quad_bounds
{
	short top, left, bottom, right;
};

inline void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

// The shader uses the selected player's colors and the supplied opacity.
// @retail 0x22bbca
void new_hud_draw_player_icon(s_bitmap_quad_bounds const *bounds, long shader_index, long bitmap_tag_index,
	long bitmap_index, long player_index, real opacity)
{
	point2f corners[k_quad_corner_count];
	box2f texture_bounds;
	// Taking these addresses keeps the parameters on the stack in the original compiler.
	(void)&shader_index;
	(void)&bitmap_tag_index;
	(void)&bitmap_index;
	(void)&player_index;
	if (shader_index != NONE && bitmap_tag_index != NONE && player_index != NONE && opacity > 0.0f)
	{
		texture_bounds.x0 = 0.0f;
		texture_bounds.x1 = 1.0f;
		texture_bounds.y0 = 0.0f;
		texture_bounds.y1 = 1.0f;
		for (long corner_index = 0; corner_index < k_quad_corner_count; ++corner_index)
		{
			bool is_bottom = corner_index > _quad_top_right;
			bool is_right = corner_index == _quad_top_right || corner_index == _quad_bottom_right;
			point2f_set(&corners[corner_index], is_right ? (real)bounds->right : (real)bounds->left,
				is_bottom ? (real)bounds->bottom : (real)bounds->top);
		}
		g_interface_draw_inputs.widget_inputs[k_player_icon_opacity_input] = opacity;
		g_interface_draw_inputs.marker_color = *g_color_rgb_red;
		g_interface_draw_inputs.marker_input = 0.0f;
		g_interface_draw_inputs.marker_opacity = opacity;
		new_hud_set_colored_player(player_index);
		interface_render_textured_widget((s_widget_quad const *)corners,
			(s_float_rect const *)&texture_bounds, bitmap_tag_index, bitmap_index, shader_index);
	}
}
