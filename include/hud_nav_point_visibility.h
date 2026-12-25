/* Checks the line of sight from a local player's head to a scripted navigation point. */

#ifndef HUD_NAV_POINT_VISIBILITY_H
#define HUD_NAV_POINT_VISIBILITY_H

union point3f;

/* The trace ignores the target object and the root of the player's unit. The waypoint stores 2 for a
   blocked sight line and 0 for a clear one. */
long __fastcall hud_nav_point_get_occlusion(
	point3f const *point0, point3f const *point1, long ignore_unit_index, long local_player_index);

#endif
