/* Builds the marker that multiplayer games show over a player: at the head of the player's unit, colored
   by voice chat and activity, or for a while at the place where the player died. */

#ifndef PLAYER_HUD_MARKERS_H
#define PLAYER_HUD_MARKERS_H

enum
{
	k_marker_activity_firing = 1,
	k_marker_activity_lean_right = 4,
	k_marker_activity_lean_left = 5
};

struct color3f;

extern color3f *g_color_rgb_gray;
extern color3f *g_color_rgb_red;
extern color3f *g_color_rgb_blue;
extern color3f *g_color_rgb_yellow;

#endif
