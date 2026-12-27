/* Checks the line of sight from a local player's head to a scripted navigation point. */

#ifndef HUD_NAV_POINT_VISIBILITY_H
#define HUD_NAV_POINT_VISIBILITY_H

union point3f;

/* Returns _nav_point_blocked if the line-of-sight trace hits anything, otherwise _nav_point_in_sight.
   Ignores the root of the player's unit and target_object_index. Pass NONE for target_object_index when
   the waypoint targets a cutscene flag (a scenario point with no object). */
long __fastcall hud_nav_point_get_occlusion(
	point3f const *head, point3f const *target, long target_object_index, long local_player_index);

#endif
