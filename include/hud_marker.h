/* A HUD marker shows where a player, an objective or a scripted waypoint is, with a pointer and up to two icons.
   Game modes and scripted waypoints fill in an s_hud_marker, or player_marker_build does it for a player.
   hud_marker_draw then draws it at its place on the screen or at the edge of the view. */

#ifndef HUD_MARKER_H
#define HUD_MARKER_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_marker_color_components = 3,
	k_hud_marker_icon_capacity = 2,
	k_hud_marker_label_index = 1, /* Every marker uses this label, the art of its pointer and border. */
	k_hud_marker_style_limit = 2
};

/* The HUD style of the local player who sees the marker. It selects a color in g_hud_marker_style_colors.
   The player's model decides it: 1 and 3 have the alternate style (new_hud_is_alternate_style). */
enum e_hud_marker_style
{
	_hud_marker_style_default = 0,
	_hud_marker_style_alternate = 1
};

#define k_marker_default_maximum_lift 0.1f /* World units, for s_hud_marker::maximum_lift. */

/* The RGB color of a marker or an icon, without alpha. It is a record of its own, so that a copy moves the bits of
   all three components at once. */
struct s_color_bits
{
	color3f rgb;
};
CHECK_SIZE(s_color_bits, k_marker_color_components * sizeof(dword));

/* One icon of a HUD marker. kind is the index of its image in the HUD globals. For a flag or bomb,
   timer_fraction shows how much of the return time or fuse is left, zero while no timer runs
   (ctf_marker_add_item_icon). player_index selects the player's appearance and colors. NONE clears the player
   selection but leaves the stored appearance and colors in place. */
struct s_marker_icon
{
	long kind;
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real timer_fraction;
	long player_index;
};

/* One HUD marker: its place in the world, its colors and up to two icons. The record takes 0x90 bytes.
   Functions such as player_marker_build and ctf_build_goal_marker fill it for hud_marker_draw.
   ctf_marker_add_item_icon can add a flag or bomb with its return or fuse timer.
   hud_marker_draw_pointer reads the color bits as real components when drawing the pointer. */
struct s_hud_marker
{
	/* Keeps the pointer visible at the edge of the view while the marker's place lies outside it. Without this flag
	   the pointer is transparent there. HUD opacity and alpha apply either way. */
	byte never_fades;
	byte has_border;  /* Frame the icons when the marker is onscreen. */
	byte unknown02[2];
	long label_index;  /* Selects the pointer and border from the HUD labels. */
	point3f position;
	real base_height;  /* World units above position, before the extra lift. */
	real maximum_lift; /* World units above base_height, but at most 35 percent of the distance from the camera. */
	real screen_height_offset; /* The HUD shifts the projected marker up by this many pixels. */
	long ignored_object_index; /* The line of sight test skips this object. */
	s_color_bits primary_color;
	s_color_bits secondary_color;
	real alpha;
	real fill_fraction;  /* 1, except for a death marker, which starts at 0 and fills as its time runs out. */
	long icon_count; /* how many of icons are in use */
	s_marker_icon icons[k_hud_marker_icon_capacity];
};

/* Each HUD style has a marker color with alpha followed by red, green and blue. */
extern color4f g_hud_marker_style_colors[k_hud_marker_style_limit];

/* Returns the RGB components of the viewing player's HUD color. An empty slot uses the default style. */
__declspec(noinline) s_color_bits *player_get_marker_color(long local_player_index);

/* Builds a player's HUD marker and returns true if the marker has a position.
   Uses the head marker found for the unit, falling back to the unit's first node. Without a unit, uses the last
   death position only if a death marker is available and its duration is nonzero.
   Otherwise returns false after filling part of the marker. */
bool player_marker_build(long player_index, s_hud_marker *hud_marker);

/* Draws one marker: its pointer, icons and border at the place on the screen of its lifted world position,
   or at the edge of the view. At the edge the pointer is visible only with never_fades, only icons with an
   edge_sequence (hud_marker_icons.h) are drawn and the border is omitted. */
void __stdcall hud_marker_draw(s_hud_marker *marker);

#endif
