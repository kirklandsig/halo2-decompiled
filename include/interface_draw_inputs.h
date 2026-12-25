/* HUD widgets share a 0x80-byte record of shader inputs. Each widget supplies its own colors,
   bitmap and marker values. The last four values hold the HUD opacity of each local player.
   The game clears the record in new_hud_allocate_state at the start of each game. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"
#include "layout_checks.h"

struct s_shader_player_values
{
	color3f marker_color;
	point3f secondary_marker_color;
	real marker_input, marker_opacity, icon_timer_fraction, marker_fill_fraction;
	/* Both interface_render_textured_widget and new_hud_draw_overlay_widget select the bitmap
	   that texture_stage_set_engine_source binds for source 16. */
	long bitmap_tag;
	long bitmap_index;
	/* Widget selectors supply four numbers that the draw code copies together. */
	union
	{
		real widget_inputs[4];
		color4f packed_widget_inputs;
	};
	color3f primary_bitmap_color, secondary_bitmap_color, tertiary_bitmap_color;
	byte unknown64[0x70 - 0x64];
	real user_values[4];
};

extern s_shader_player_values g_interface_draw_inputs;

CHECK_SIZE(s_shader_player_values, 0x80);
CHECK_OFFSET(s_shader_player_values, widget_inputs, 0x30);
CHECK_OFFSET(s_shader_player_values, tertiary_bitmap_color, 0x58);
CHECK_OFFSET(s_shader_player_values, user_values, 0x70);

#endif
