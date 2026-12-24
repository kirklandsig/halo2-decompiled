/* MAP_MARKER_LISTS.H: the 0x90 byte marker list the multiplayer engines build for
   a player or a point (162550, 243ed0, 2440a0) and pass to 24e59f */

#ifndef MAP_MARKER_LISTS_H
#define MAP_MARKER_LISTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* a color copied as three dwords */
struct s_color_bits
{
	dword v[3];
};

struct s_list_item
{
	long kind;
	s_color_bits a;
	s_color_bits b;
	real r;
	long index;
};

struct s_marker_list
{
	byte b0;
	byte b1;
	byte unknown02[2];
	long l4;
	point3f position;
	real r14;
	real r18;
	real r1c;
	long l20;
	s_color_bits color24;
	s_color_bits color30;
	real r3c;
	real r40;
	long count;
	s_list_item items[2];
};

/* the two marker colors, alpha then red, green and blue (ctf_assault.cpp) */
extern color4f g_hud_marker_style_colors[2];

/* the color of a player's markers (player_marker_color.cpp) */
__declspec(noinline) s_color_bits *player_get_marker_color(long player_index);

/* the marker list over a player (player_hud_markers.cpp) */
bool player_marker_build(long player_index, s_marker_list *list);

/* not decompiled yet (src/stubs/multiplayer_mode_classes.cpp) */
void __stdcall hud_marker_draw_list(s_marker_list *list);

#endif
