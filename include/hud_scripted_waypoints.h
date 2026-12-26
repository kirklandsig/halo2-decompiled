/* Scripts can mark up to four objects or cutscene flags for each local player. */

#ifndef HUD_SCRIPTED_WAYPOINTS_H
#define HUD_SCRIPTED_WAYPOINTS_H

#include "base_definitions.h"

/* What a waypoint marks. NONE marks a free slot. */
enum e_nav_point_target
{
	_nav_point_target_cutscene_flag = 0,
	_nav_point_target_object
};

/* s_nav_point::occlusion: whether something stands between the player's head and the target. */
enum e_nav_point_occlusion
{
	_nav_point_in_sight = 0,
	_nav_point_blocked = 2
};

enum { k_nav_points_per_player = 4 };

struct s_nav_point
{
	short type;
	short target_type : 4;
	short occlusion : 4;
	short unknown : 8;
	real vertical_offset;
	long target_index;
};

/* The waypoints of one local player. */
struct s_nav_points
{
	s_nav_point points[k_nav_points_per_player];
};

void __fastcall hud_nav_points_initialize();

/* An existing target keeps its slot when its type or height changes. A new target takes the last free slot
   and is ignored if all four slots are full. */
void __fastcall hud_nav_set_player_waypoint(
	long player_index, short navpoint_index, short target_type, long target_index, real vertical_offset);

void __fastcall hud_nav_remove_player_waypoint(long player_index, short target_type, long target_index);

/* While the player has a unit, the HUD checks sight lines from its head to each target at the scripted
   height. A missing object or one with a depleted body frees its slot. */
void __stdcall hud_nav_refresh_waypoint_visibility(long local_player_index);

/* Each point uses the same marker kind and the current view's HUD color. hud_marker_draw_list checks
   visibility from the camera as needed and ignores the stored occlusion. */
void __fastcall hud_nav_points_draw(long local_player_index);

extern s_nav_points *g_hud_player_waypoints;

#endif
