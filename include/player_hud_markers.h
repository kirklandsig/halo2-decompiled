/* Activity codes for player markers on the multiplayer HUD and pointers to the RGB parts of four
   opaque colors (real_math_types.h). player_marker_build is declared in map_marker_lists.h. */

#ifndef PLAYER_HUD_MARKERS_H
#define PLAYER_HUD_MARKERS_H

/* Activity codes used by player_marker_set_activity. The HUD uses them to choose the secondary color. */
enum
{
	k_marker_activity_firing = 1,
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
