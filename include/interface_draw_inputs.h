/* INTERFACE_DRAW_INPUTS.H: the values the interface draws its widgets with
   (0x4e6950, 0x80 bytes, defined in new_hud_state_and_layouts.cpp). 0x139130 clears the
   whole record for each game. Whatever is drawing sets the bitmap, the colors
   and the values before them; the last four are a value for each user. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"

struct s_shader_player_values
{
	color3f field_0;
	point3f field_c;
	real value18, value1c, value20, value24;
	long bitmap_tag;	/* set by 0x22a664 and 0x22b8e2, read by 0x19530 */
	long bitmap_index;
	byte unknown30[0x3c - 0x30];
	real value3c;
	byte unknown40[0x70 - 0x40];
	real user_values[4];
};

extern s_shader_player_values g_4e6950;

/* retail reads these places of the record by their own addresses */
#define g_4e6978 (g_4e6950.bitmap_tag)
#define g_4e697c (g_4e6950.bitmap_index)
#define g_4e69c0 (g_4e6950.user_values)

typedef char assert_interface_draw_inputs_size[(sizeof(s_shader_player_values) == 0x80) ? 1 : -1];

#endif
