/* Multiplayer games mark a player or an objective with up to two icons at one world position.
   The HUD projects the marker onto the screen or points toward it at the edge of the view. */

#ifndef MAP_MARKER_LISTS_H
#define MAP_MARKER_LISTS_H

#include "base_definitions.h"
#include "real_math_types.h"

enum
{
	k_marker_color_components = 3,
	k_hud_marker_icon_capacity = 2,
	k_hud_marker_style_limit = 2
};

/* The marker list copies the bits of the red, green and blue components together. */
struct s_color_bits
{
	dword v[k_marker_color_components];
};

/* One image in a HUD marker. kind selects the HUD image and timer_fraction gives the fraction of the fuse or
   return time left. A player index of NONE omits the player emblem. */
struct s_marker_icon
{
	long kind;
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real timer_fraction;
	long player_index;
};

/* player_marker_build and ctf_build_goal_marker fill this 0x90-byte list for hud_marker_draw_list.
   ctf_marker_add_item_icon can add a flag or bomb with its return or fuse timer. */
struct s_marker_list
{
	byte never_fades; /* the pointer and the border stay at full strength */
	byte has_border;  /* around the icons */
	byte unknown02[2];
	long label_index;  /* Selects the pointer and border from the HUD labels. */
	point3f position;
	real base_height;  /* World units above position, before the extra lift. */
	real maximum_lift; /* The HUD caps the lift above base_height at 35 percent of the camera distance. */
	real screen_height_offset; /* The HUD shifts the projected marker up by this many pixels. */
	long ignored_object_index; /* The line of sight test skips this object. */
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real alpha;
	real fill_fraction;  /* A death marker fills from 0 to 1 as its timer expires. */
	long count;
	s_marker_icon items[k_hud_marker_icon_capacity];
};

/* Each HUD style has a marker color with alpha followed by red, green and blue. */
extern color4f g_hud_marker_style_colors[k_hud_marker_style_limit];

/* Returns the RGB components of the viewing player's HUD color. An empty slot uses the default style. */
__declspec(noinline) s_color_bits *player_get_marker_color(long local_player_index);

/* Places the marker at the head of a live unit. Without a unit, uses a valid death position and a nonzero
   timer. Returns false when neither is available. */
bool player_marker_build(long player_index, s_marker_list *list);

/* Projects the lifted world position and draws the pointer, icons and border. Targets outside the view get a
   pointer at the screen edge. */
void __stdcall hud_marker_draw_list(s_marker_list *list);

#endif
