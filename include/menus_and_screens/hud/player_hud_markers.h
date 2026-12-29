/* Activity codes for player markers on the multiplayer HUD and pointers to the RGB parts of four
   opaque colors (real_math_types.h). player_marker_build is declared in hud_marker.h. */

#ifndef PLAYER_HUD_MARKERS_H
#define PLAYER_HUD_MARKERS_H

/* What the marker over a player's head can report (player_marker_set_activity). The HUD chooses the marker's
   secondary color by it. */
enum e_marker_activity
{
	k_no_marker_activity = 0,
	k_marker_activity_firing = 1,
	k_marker_activity_white = 2,  /* a white border; no caller of player_marker_set_activity uses this code */
	k_marker_activity_damaged = 3,  /* a hit */
	k_marker_activity_lean_right = 4,
	k_marker_activity_lean_left = 5
};

struct color3f;

/* These point at the RGB components of the opaque colors. */
extern color3f *g_color_rgb_gray;
extern color3f *g_color_rgb_red;
extern color3f *g_color_rgb_blue;
extern color3f *g_color_rgb_yellow;

#endif
