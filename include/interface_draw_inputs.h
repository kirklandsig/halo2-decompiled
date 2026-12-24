/* HUD widgets share a 0x80-byte record of shader inputs. Each widget supplies its own colors,
   bitmap and marker values. The last four values hold the HUD opacity of each local player.
   The game clears the record in new_hud_allocate_state at the start of each game. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"

struct s_shader_player_values
{
	color3f marker_color;
	point3f secondary_marker_color;
	real value18, marker_opacity, icon_timer_fraction, marker_fill_fraction;
	/* Both interface_render_textured_widget and new_hud_draw_overlay_widget select the bitmap
	   that texture_stage_set_engine_source binds for source 16. */
	long bitmap_tag;
	long bitmap_index;
	byte unknown30[0x3c - 0x30];
	real widget_blue;
	byte unknown40[0x70 - 0x40];
	real user_values[4];
};

extern s_shader_player_values g_interface_draw_inputs;

typedef char assert_interface_draw_inputs_size[(sizeof(s_shader_player_values) == 0x80) ? 1 : -1];

#endif
