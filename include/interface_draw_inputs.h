/* INTERFACE_DRAW_INPUTS.H: the values the interface draws its widgets with
   (0x4e6950, 0x80 bytes, defined in new_hud_state_and_layouts.cpp). 0x139130 clears the
   whole record for each game. Whatever is drawing sets the bitmap, the colors
   and the values before them; the last four are a value for each user. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"

struct s_shader_player_values
{
	color3f marker_color;
	point3f secondary_marker_color;
	real value18, marker_opacity, icon_timer_fraction, marker_fill_fraction;
	long bitmap_tag;	/* set by 0x22a664 and 0x22b8e2, read by 0x19530 */
	long bitmap_index;
	byte unknown30[0x3c - 0x30];
	real widget_blue;
	byte unknown40[0x70 - 0x40];
	real user_values[4];
};

extern s_shader_player_values g_interface_draw_inputs;

typedef char assert_interface_draw_inputs_size[(sizeof(s_shader_player_values) == 0x80) ? 1 : -1];

#endif
