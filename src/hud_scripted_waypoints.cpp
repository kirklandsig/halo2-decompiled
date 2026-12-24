// @flags /O1 /Ob1 /arch:SSE /Gr
#include "view_context_storage.h"
/* HUD_SCRIPTED_WAYPOINTS.CPP: the navigation points of the HUD (g_hud_player_waypoints): four
   points for each local user, each naming an object, a type and a team */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_state_memory.h"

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

// Adds a local navigation point or updates its type and height if the object or flag is already marked.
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

// Marks an object or cutscene flag for every local player on the specified team.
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

// Removes the navigation point for the given object or cutscene flag from one local player.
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

// Removes the specified object or flag marker for every local player on the given team.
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

// Drops invalid object targets and tests sight lines from the local unit to the remaining points.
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
					long local_10;
					object_center_and_radius(object_index, &destination, &local_10);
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


// Draws each active navigation marker in the local HUD color at the specified height above its target.
// @retail 0x24da7d
void hud_nav_points_draw(long arg_0)
{
	if (arg_0 != NONE)
	{
		long local_0;
		if (local_player_is_active(arg_0))
		{
			long local_1 = player_get_index(arg_0);
			local_0 = *(long *)(g_player_records->data + (local_1 & 0xffff) * 0x21c + 0x2c);
		}
		else
			local_0 = NONE;
		if (local_0 != NONE && *(long *)((byte *)g_hud_tag_settings + 0x120) != NONE)
		{
			s_nav_points *local_2 = &g_hud_player_waypoints[arg_0];
			for (long local_3 = 0; (short)local_3 < 4; ++local_3)
			{
				s_nav_point *local_4 = &local_2->points[(short)local_3];
				if (local_4->type != NONE && local_4->object_index != NONE && local_4->team != NONE)
				{
					point3f local_5;
					long local_6;
					switch (local_4->team)
					{
					case 0:
						local_5 = ((s_nav_point_scenario_view *)g_scenario)->cutscene_flags[local_4->object_index].position;
						break;
					case 1:
						if (!object_try_get(local_4->object_index, NONE))
							continue;
						object_center_and_radius(local_4->object_index, &local_5, &local_6);
						break;
					default:
						__assume(0);
					}
					local_5.z += local_4->value;
					s_marker_list local_7;
					local_7.b0 = true;
					local_7.b1 = true;
					local_7.label_index = 1;
					local_7.position = local_5;
					local_7.base_height = 0.0f;
					local_7.maximum_lift = 0.0f;
					local_7.screen_height_offset = 0.0f;
					local_7.ignored_object_index = NONE;
					local_7.primary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					local_7.secondary_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					local_7.alpha = 1.0f;
					local_7.fill_fraction = 1.0f;
					local_7.count = 1;
					local_7.items[0].kind = 0;
					local_7.items[0].a = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					local_7.items[0].b = *player_get_marker_color(g_render_view_storage.view_context.local_user);
					local_7.items[0].r = 1.0f;
					local_7.items[0].index = NONE;
					hud_marker_draw_list(&local_7);
				}
				else
					local_4->team = NONE;
			}
		}
	}
}
