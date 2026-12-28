// @flags /O1 /Ob1 /arch:SSE /Gr
/* Scripts can mark up to four objects or cutscene flags for each local player.
   Team commands add or remove the same target for each local member of the team.
   hud_nav_refresh_waypoint_visibility checks the sight lines from the player's head and saves the result.
   hud_nav_points_draw draws the markers and does not use that result. */

#include "layout_checks.h"
#include "view_context_storage.h"
#include "player_datum.h"
#include "base_definitions.h"
#include "globals.h"
#include "hud_status.h"
#include "data_array.h"
#include "game_state_memory.h"
#include "hud_scripted_waypoints.h"
#include "local_player_lookup.h"
#include "unit_object_type.h"
#include "object_queries.h"
#include "object_bounds.h"
#include "hud_nav_point_visibility.h"
#include "map_marker_lists.h"
#include "cutscene_points.h"

/* The art of a waypoint's marker in the HUD globals. The label index selects the pointer and border from labels.
   The icon index selects the icon from images. */
enum
{
	k_waypoint_label_index = 1,
	k_waypoint_icon_index = 0
};

s_nav_points *g_hud_player_waypoints;

// Reserves the marks of the local players in the game state.
// @retail 0x24d6c7
void hud_nav_points_initialize()
{
	g_hud_player_waypoints = (s_nav_points *)game_state_reserve_block("unknown", "unknown",
		k_hud_user_count * sizeof(s_nav_points));
}

// Adds or updates a scripted waypoint for a local player. navpoint_index is the waypoint type that the script passes.
// The slot stores it, but all types are drawn alike. The target type and index identify the slot,
// so changing the navpoint index or vertical offset keeps that slot. A new target takes the last free slot, if any.
// @retail 0x24d6d7
void hud_nav_set_player_waypoint(long player_index, short navpoint_index, short target_type, long target_index,
	real vertical_offset)
{
	if (player_index != NONE)
	{
		long user_index = PLAYER_DATUM_AT(player_index)->user_index;

		if (user_index != NONE && target_index != NONE && navpoint_index != NONE)
		{
			s_nav_points *points = &g_hud_player_waypoints[user_index];
			short free_index = NONE;
			short i;

			for (i = 0; i < k_nav_points_per_player; i++)
			{
				s_nav_point *point = &points->points[i];

				if (point->target_type == target_type && point->target_index == target_index)
				{
					point->type = navpoint_index;
					point->vertical_offset = vertical_offset;
					return;
				}
				if (point->target_type == NONE)
					free_index = i;
			}

			if (free_index != NONE)
			{
				s_nav_point *point = &points->points[free_index];

				point->vertical_offset = vertical_offset;
				point->target_type = target_type;
				point->target_index = target_index;
				point->type = navpoint_index;
			}
		}
	}
}

// Marks a target for each local player of a team.
// @retail 0x24d7ac
void __stdcall hud_set_team_waypoint(short navpoint_index, short player_team, short target_type, long target_index,
	real vertical_offset)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;

		if (player->user_index != NONE && player_team == player->team)
			hud_nav_set_player_waypoint(iterator.datum_index, navpoint_index, target_type, target_index, vertical_offset);
	}
}

// Removes the mark of a target for a player.
// @retail 0x24d806
void hud_nav_remove_player_waypoint(long player_index, short target_type, long target_index)
{
	if (player_index != NONE)
	{
		long user_index = PLAYER_DATUM_AT(player_index)->user_index;

		if (user_index != NONE && target_index != NONE)
		{
			s_nav_points *points = &g_hud_player_waypoints[user_index];

			for (short i = 0; i < k_nav_points_per_player; i++)
			{
				s_nav_point *point = &points->points[i];

				if (point->target_type == target_type && point->target_index == target_index)
				{
					point->target_type = NONE;
					point->target_index = NONE;
					point->type = NONE;
					break;
				}
			}
		}
	}
}

// Removes the mark of a target for each local player of a team.
// @retail 0x24d877
void __stdcall hud_remove_team_waypoint(short player_team, short target_type, long target_index)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;

		if (player->user_index != NONE && player_team == player->team)
			hud_nav_remove_player_waypoint(iterator.datum_index, target_type, target_index);
	}
}

// Records whether each waypoint is in sight from the head of the player's unit.
// With a unit, the HUD tests each target at the scripted height and frees the slot of a missing
// object or one with a depleted body. Without a unit, it skips both checks.
// @retail 0x24d8d3
void __stdcall hud_nav_refresh_waypoint_visibility(long local_player_index)
{
	s_nav_points *points = &g_hud_player_waypoints[local_player_index];
	long unit_index;
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
	}
	else
		unit_index = NONE;
	for (long i = 0; i < k_nav_points_per_player; ++i)
	{
		s_nav_point *point = &points->points[i];
		if (point->type != NONE && point->target_index != NONE && point->target_type != NONE)
		{
			if (unit_index != NONE)
			{
				point3f origin;
				point3f destination;
				long ignore_index = NONE;
				unit_locate_head(unit_index, &origin);
				// A waypoint stays on a flag or follows an object's center.
				switch (point->target_type)
				{
				case _nav_point_target_cutscene_flag:
					destination = g_scenario->cutscene_flags[point->target_index].position;
					break;
				case _nav_point_target_object:
				{
					long target_index = point->target_index;
					s_object_vitality_flags *object = (s_object_vitality_flags *)object_try_get(target_index, NONE);
					ignore_index = target_index;
					if (!object || TEST_FIELD_BIT(object->body_depleted))
					{
						point->target_index = NONE;
						point->target_type = NONE;
						point->type = NONE;
						continue;
					}
					long radius_bits;
					object_center_and_radius(target_index, &destination, &radius_bits);
					break;
				}
				}
				// The sight test ignores the target object itself.
				destination.z += point->vertical_offset;
				point->occlusion = hud_nav_point_get_occlusion(&origin, &destination, ignore_index, local_player_index);
			}
		}
		else
			point->target_type = NONE;
	}
}

// Draws the local player's scripted waypoints over their objects or flags at the scripted height.
// Drawing ignores the stored occlusion. The marker renderer can trace again from the camera,
// this time without excluding the target object.
// @retail 0x24da7d
void hud_nav_points_draw(long local_player_index)
{
	if (local_player_index != NONE)
	{
		long unit_index;
		if (local_player_is_active(local_player_index))
		{
			long player_index = player_get_index(local_player_index);
			unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
		}
		else
			unit_index = NONE;

		// Scripted waypoints require a tag in the HUD globals.
		if (unit_index != NONE && g_hud_tag_settings->scripted_waypoint_tag_index != NONE)
		{
			s_nav_points *waypoints = &g_hud_player_waypoints[local_player_index];
			for (long point_index = 0; (short)point_index < k_nav_points_per_player; ++point_index)
			{
				s_nav_point *point = &waypoints->points[(short)point_index];
				if (point->type != NONE && point->target_index != NONE && point->target_type != NONE)
				{
					// Follow the target even if it has moved since the last visibility check.
					point3f target;
					long radius_bits;
					switch (point->target_type)
					{
					case _nav_point_target_cutscene_flag:
						target = g_scenario->cutscene_flags[point->target_index].position;
						break;
					case _nav_point_target_object:
						if (!object_try_get(point->target_index, NONE))
							continue;
						object_center_and_radius(point->target_index, &target, &radius_bits);
						break;
					default:
						__assume(0);
					}
					target.z += point->vertical_offset;

					// All scripted waypoints use the same icon, regardless of their script type.
					s_marker_list markers;
					markers.never_fades = true;
					markers.has_border = true;
					markers.label_index = k_waypoint_label_index;
					markers.position = target;
					markers.base_height = 0.0f;
					markers.maximum_lift = 0.0f;
					markers.screen_height_offset = 0.0f;
					markers.ignored_object_index = NONE;
					markers.primary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.secondary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.alpha = 1.0f;
					markers.fill_fraction = 1.0f;
					markers.count = 1;
					markers.items[0].kind = k_waypoint_icon_index;
					markers.items[0].primary_color =
						*player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.items[0].secondary_color =
						*player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.items[0].timer_fraction = 1.0f;
					markers.items[0].player_index = NONE;
					hud_marker_draw_list(&markers);
				}
				else
					point->target_type = NONE;
			}
		}
	}
}
