/* The HUD marks players, objectives and scripted waypoints with up to two icons at one world position.
   It projects the marker onto the screen or places it at the edge of the view. */

#ifndef MAP_MARKER_LISTS_H
#define MAP_MARKER_LISTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_marker_color_components = 3,
	k_hud_marker_icon_capacity = 2,
	k_hud_marker_label_index = 1,
	k_hud_marker_style_limit = 2
};

/* The HUD style of the local player who sees the marker. It selects a color in g_hud_marker_style_colors.
   Player models 1 and 3 have the alternate style (new_hud_is_alternate_style). */
enum e_hud_marker_style
{
	_hud_marker_style_default = 0,
	_hud_marker_style_alternate = 1
};

#define k_marker_default_maximum_lift 0.1f

/* The RGB color of a marker or an icon, without alpha.
   The marker list copies the bits of the red, green and blue components together. */
struct s_color_bits
{
	color3f rgb;
};
CHECK_SIZE(s_color_bits, k_marker_color_components * sizeof(dword));

/* One image in a HUD marker. kind selects the HUD image. For a flag or bomb, timer_fraction gives the
   fraction of the return time or fuse left. player_index selects the player's appearance and colors.
   NONE clears the player selection but leaves the stored appearance and colors in place. */
struct s_marker_icon
{
	long kind;
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real timer_fraction;
	long player_index;
};

/* One HUD marker: its place in the world, its colors and up to two icons. The record takes 0x90 bytes.
   Functions such as player_marker_build and ctf_build_goal_marker fill it for hud_marker_draw_list.
   ctf_marker_add_item_icon can add a flag or bomb with its return or fuse timer.
   hud_marker_draw_pointer reads the color bits as real components when drawing the pointer. */
struct s_marker_list
{
	byte never_fades; /* Skip the pointer and border fade. HUD opacity and alpha still apply. */
	byte has_border;  /* Frame the icons when the marker is onscreen. */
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

/* Builds a player's HUD marker and returns true if the marker has a position.
   Uses the unit's head marker, falling back to its first node. Without a unit, uses the last
   death position only if a death marker is available and its duration is nonzero.
   Otherwise returns false after filling part of the list. */
bool player_marker_build(long player_index, s_marker_list *list);

/* Projects the lifted world position and draws the pointer, icons and border.
   At the screen edge an icon needs a bitmap sequence for offscreen targets.
   The pointer is visible there only with never_fades. The border is omitted. */
void __stdcall hud_marker_draw_list(s_marker_list *list);

#endif
