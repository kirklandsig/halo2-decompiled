/* Checks the line of sight from a local player's head to a scripted navigation point. */

#ifndef HUD_NAV_POINT_VISIBILITY_H
#define HUD_NAV_POINT_VISIBILITY_H

union point3f;

/* Return _nav_point_blocked if the trace hits anything, otherwise _nav_point_in_sight.
   Ignore the root of the player's unit and the target object. Use NONE for a cutscene flag. */
long __fastcall hud_nav_point_get_occlusion(
	point3f const *head, point3f const *target, long target_object_index, long local_player_index);

#endif
