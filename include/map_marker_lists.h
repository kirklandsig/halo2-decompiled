/* Multiplayer games mark a player or an objective with up to two icons at one world position.
   The HUD projects the marker onto the screen or points toward it at the edge of the view. */

#ifndef MAP_MARKER_LISTS_H
#define MAP_MARKER_LISTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Each color copies the red, green and blue components as three 32-bit words. */
struct s_color_bits
{
	dword v[3];
};

/* Each icon has its own colors, timer fraction (r) and player index for coloring. */
struct s_list_item
{
	long kind;
	s_color_bits a;
	s_color_bits b;
	real r;
	long index;
};

/* player_marker_build and ctf_build_goal_marker fill this 0x90-byte list for hud_marker_draw_list.
   ctf_marker_add_item_icon can add a flag or bomb with its return or fuse timer. */
struct s_marker_list
{
	byte b0; /* This flag keeps the pointer and border from fading. */
	byte b1; /* This flag enables the border around the icons. */
	byte unknown02[2];
	long label_index;
	point3f position;
	real base_height;
	real maximum_lift; /* The HUD caps the lift above base_height at 35 percent of the camera distance. */
	real screen_height_offset; /* The HUD shifts the projected marker up by this many pixels. */
	long ignored_object_index; /* The line of sight test skips this object. */
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real alpha;
	real fill_fraction;
	long count;
	s_list_item items[2];
};

/* Each HUD style has a marker color with alpha followed by red, green and blue. */
extern color4f g_hud_marker_style_colors[2];

/* The local player viewing the marker determines which of the two colors to use. */
__declspec(noinline) s_color_bits *player_get_marker_color(long player_index);

/* A player without a unit gets a death marker if the death position is valid and the duration
   is nonzero. The remaining ticks determine how much of the marker is filled. */
bool player_marker_build(long player_index, s_marker_list *list);

void __stdcall hud_marker_draw_list(s_marker_list *list);

#endif
