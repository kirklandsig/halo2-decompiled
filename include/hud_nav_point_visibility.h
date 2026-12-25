/* Checks the line of sight from a local player's head to a scripted navigation point. */

#ifndef HUD_NAV_POINT_VISIBILITY_H
#define HUD_NAV_POINT_VISIBILITY_H

union point3f;

/* Gives an e_nav_point_occlusion. The trace ignores the target object and the root of the player's unit. */
long __fastcall hud_nav_point_get_occlusion(
	point3f const *head, point3f const *target, long target_object_index, long local_player_index);

#endif
