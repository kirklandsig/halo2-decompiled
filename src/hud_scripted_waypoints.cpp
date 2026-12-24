// @flags /O1 /Ob1 /arch:SSE /Gr
/* Scripts can mark up to four objects or cutscene flags for each local player.
   Team commands add or remove the same target for each local member of the team. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_state_memory.h"

/* The team field identifies the target kind. It holds 0 for a cutscene flag, 1 for an object
   and NONE for a free slot. The value is a vertical offset in world units. */
struct s_nav_point
{
	short type;
	short team : 4;
	short occlusion : 4;
	short unknown : 8;
	real value;
	long object_index;
};

struct s_nav_points
{
	s_nav_point points[4];
};

struct s_nav_point_player
{
	byte unknown00[0x28];
	short user_index;
	byte unknown2a[0xc0 - 0x2a];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

s_nav_points *g_hud_player_waypoints;

static inline s_nav_point_player *nav_point_player_get(long player_index)
{
	return (s_nav_point_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_nav_point_player));
}

// @retail 0x24d6c7
void hud_nav_points_initialize()
{
	g_hud_player_waypoints = (s_nav_points *)game_state_reserve_block("unknown", "unknown", 4 * sizeof(s_nav_points));
}

// An existing target keeps its slot when its type or height changes. A new target takes the
// last free slot and is ignored if all four slots are full.
// @retail 0x24d6d7
void hud_nav_set_player_waypoint(long player_index, short type, short team, long object_index, real value)
{
	if (player_index != NONE)
	{
		long user_index = nav_point_player_get(player_index)->user_index;

		if (user_index != NONE && object_index != NONE && type != NONE)
		{
			s_nav_points *points = &g_hud_player_waypoints[user_index];
			short free_index = NONE;
			short i;

			for (i = 0; i < 4; i++)
			{
				s_nav_point *point = &points->points[i];

				if (point->team == team && point->object_index == object_index)
				{
					point->type = type;
					point->value = value;
					return;
				}
				if (point->team == NONE)
					free_index = i;
			}

			if (free_index != NONE)
			{
				s_nav_point *point = &points->points[free_index];

				point->value = value;
				point->team = team;
				point->object_index = object_index;
				point->type = type;
			}
		}
	}
}

// @retail 0x24d7ac
void __stdcall hud_set_team_waypoint(short type, short player_team, short is_object, long object_index, real value)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_nav_point_player *player = (s_nav_point_player *)iterator.datum;

		if (player->user_index != NONE && player_team == player->team)
			hud_nav_set_player_waypoint(iterator.datum_index, type, is_object, object_index, value);
	}
}

// @retail 0x24d806
void hud_nav_remove_player_waypoint(long player_index, short team, long object_index)
{
	if (player_index != NONE)
	{
		long user_index = nav_point_player_get(player_index)->user_index;

		if (user_index != NONE && object_index != NONE)
		{
			s_nav_points *points = &g_hud_player_waypoints[user_index];

			for (short i = 0; i < 4; i++)
			{
				s_nav_point *point = &points->points[i];

				if (point->team == team && point->object_index == object_index)
				{
					point->team = NONE;
					point->object_index = NONE;
					point->type = NONE;
					break;
				}
			}
		}
	}
}

// @retail 0x24d877
void __stdcall hud_remove_team_waypoint(short player_team, short is_object, long object_index)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_nav_point_player *player = (s_nav_point_player *)iterator.datum;

		if (player->user_index != NONE && player_team == player->team)
			hud_nav_remove_player_waypoint(iterator.datum_index, is_object, object_index);
	}
}

bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
void unit_locate_head(long unit_index, point3f *position);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void object_center_and_radius(dword handle, point3f *position, long *out);
long hud_nav_point_get_occlusion(point3f const *point0, point3f const *point1,
	long ignore_unit_index, long local_player_index);

struct s_nav_point_object_view
{
	byte field_00[0x10a];
	word field_10a_0 : 2;
	word body_depleted : 1;
	word field_10a_3 : 13;
};

struct s_nav_point_cutscene_flag
{
	byte field_00[0x24];
	point3f position;
	byte field_30[8];
};

struct s_nav_point_scenario_view
{
	byte field_00[0x1e4];
	s_nav_point_cutscene_flag *cutscene_flags;
};

// While the player has a unit, the HUD checks sight lines from its head to each target
// at the scripted height. A missing object or one with a depleted body frees its slot.
// @retail 0x24d8d3
void __stdcall hud_nav_refresh_waypoint_visibility(long local_player_index)
{
	s_nav_points *points = &g_hud_player_waypoints[local_player_index];
	long unit_index;
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
	}
	else
		unit_index = NONE;
	for (long i = 0; i < 4; ++i)
	{
		s_nav_point *point = &points->points[i];
		if (point->type != NONE && point->object_index != NONE && point->team != NONE)
		{
			if (unit_index != NONE)
			{
				point3f origin;
				point3f destination;
				long ignore_index = NONE;
				unit_locate_head(unit_index, &origin);
				switch (point->team)
				{
				case 0:
					destination = ((s_nav_point_scenario_view *)g_scenario)->cutscene_flags[point->object_index].position;
					break;
				case 1:
				{
					long object_index = point->object_index;
					s_nav_point_object_view *object = (s_nav_point_object_view *)object_try_get(object_index, NONE);
					ignore_index = object_index;
					if (!object || TEST_FIELD_BIT(object->body_depleted))
					{
						point->object_index = NONE;
						point->team = NONE;
						point->type = NONE;
						continue;
					}
					long radius_bits;
					object_center_and_radius(object_index, &destination, &radius_bits);
					break;
				}
				}
				destination.z += point->value;
				point->occlusion = hud_nav_point_get_occlusion(&origin, &destination, ignore_index, local_player_index);
			}
		}
		else
			point->team = NONE;
	}
}

#include "map_marker_lists.h"

// Each point uses the same marker kind and the current view's HUD color.
// hud_marker_draw_list checks visibility from the camera as needed and ignores the stored occlusion.
// The position follows the object or flag, with the script's height offset applied.
// @retail 0x24da7d
void hud_nav_points_draw(long local_player_index)
{
	if (local_player_index != NONE)
	{
		long unit_index;
		if (local_player_is_active(local_player_index))
		{
			long player_index = player_get_index(local_player_index);
			unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
		}
		else
			unit_index = NONE;
		if (unit_index != NONE && *(long *)((byte *)g_hud_tag_settings + 0x120) != NONE)
		{
			s_nav_points *waypoints = &g_hud_player_waypoints[local_player_index];
			for (long point_index = 0; (short)point_index < 4; ++point_index)
			{
				s_nav_point *point = &waypoints->points[(short)point_index];
				if (point->type != NONE && point->object_index != NONE && point->team != NONE)
				{
					point3f target;
					long radius_bits;
					switch (point->team)
					{
					case 0:
						target = ((s_nav_point_scenario_view *)g_scenario)->cutscene_flags[point->object_index].position;
						break;
					case 1:
						if (!object_try_get(point->object_index, NONE))
							continue;
						object_center_and_radius(point->object_index, &target, &radius_bits);
						break;
					default:
						__assume(0);
					}
					target.z += point->value;
					s_marker_list markers;
					markers.b0 = true;
					markers.b1 = true;
					markers.label_index = 1;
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
					markers.items[0].kind = 0;
					markers.items[0].a = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.items[0].b = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					markers.items[0].r = 1.0f;
					markers.items[0].index = NONE;
					hud_marker_draw_list(&markers);
				}
				else
					point->team = NONE;
			}
		}
	}
}
