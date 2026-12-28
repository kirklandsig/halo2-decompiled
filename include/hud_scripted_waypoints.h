/* Scripts can mark up to four objects or cutscene flags for each local player.
   Team commands apply to each local member of the team. Their declarations are in hs_game_evaluators.h. */

#ifndef HUD_SCRIPTED_WAYPOINTS_H
#define HUD_SCRIPTED_WAYPOINTS_H

#include "base_definitions.h"

/* Scripts mark either a position in the scenario or a moving object. */
enum e_nav_point_target
{
	_nav_point_target_cutscene_flag = 0,
	_nav_point_target_object
};

/* The sight test runs from the player's head to the target at the scripted height. */
enum e_nav_point_occlusion
{
	_nav_point_in_sight = 0,
	_nav_point_blocked = 2
};

enum { k_nav_points_per_player = 4 };

/* One slot in a local player's list of scripted waypoints. */
struct s_nav_point
{
	short type; /* Navpoint index, the waypoint type that the script passes. Drawing uses the same icon for all types. */
	short target_type : 4; /* e_nav_point_target or NONE for a free slot. */
	short occlusion : 4; /* e_nav_point_occlusion after a visibility update. */
	short unknown : 8;
	real vertical_offset; /* World units above the flag or object center. */
	long target_index; /* Cutscene flag or object index, NONE when removed. */
};

/* The waypoints of one local player. */
struct s_nav_points
{
	s_nav_point points[k_nav_points_per_player];
};

extern s_nav_points *g_hud_player_waypoints;

/* Reserve space for all local players. hud_reset_for_map marks the slots free. */
void __fastcall hud_nav_points_initialize();

/* Adds or updates a scripted waypoint for a local player. player_index names a player datum, and its user_index
   selects the list of waypoints. The function does nothing for nonlocal players and NONE indices.
   If a slot has the same target type and target index, its navpoint index and height change in place.
   Otherwise the waypoint takes the last free slot. A new target is ignored when all slots are taken. */
void __fastcall hud_nav_set_player_waypoint(
	long player_index, short navpoint_index, short target_type, long target_index, real vertical_offset);

/* Free the first matching target for a local player. A missing target has no effect. */
void __fastcall hud_nav_remove_player_waypoint(long player_index, short target_type, long target_index);

/* Record whether each waypoint is in sight from the head of the player's unit.
   With a unit, test each target at the scripted height and free the slot of a missing object
   or one with a depleted body. Without a unit, skip both checks. */
void __stdcall hud_nav_refresh_waypoint_visibility(long local_player_index);

/* Draw the local player's scripted waypoints in the current view's HUD color.
   Drawing requires a local unit and the waypoint tag in the HUD globals.
   The marker renderer can trace again from the camera. It ignores stored occlusion
   and allows the target object itself to block the trace. */
void __fastcall hud_nav_points_draw(long local_player_index);

#endif
