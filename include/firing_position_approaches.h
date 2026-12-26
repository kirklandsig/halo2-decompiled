/* Actors on foot need room to enter cover. Flying actors can use flight points linked to the area. */

#ifndef FIRING_POSITION_APPROACHES_H
#define FIRING_POSITION_APPROACHES_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_path_node_position;
union point3f;
union vector3f;

enum e_flight_point_access
{
	_flight_point_access_untested = 0,
	_flight_point_access_clear = 1,
	_flight_point_access_blocked = 2
};

enum { k_flight_group_mask_words = 2 };

/* The structure holds ordered groups of points. Each firing area links to points in those groups. */
struct s_flight_group_descriptor
{
	long point_count;
	point3f *points;
};

struct s_flight_group_directory
{
	byte unknown00[0x40];
	long group_count;
	s_flight_group_descriptor *groups;
};

struct s_area_flight_link
{
	short group_index;
	short point_index;
};

/* Each link contributes its entire group, regardless of the particular point it names. */
struct s_firing_area_path_links
{
	byte unknown00[0x80];
	long link_count;
	s_area_flight_link *links;
};

CHECK_SIZE(s_flight_group_descriptor, 8);
CHECK_OFFSET(s_flight_group_directory, groups, 0x44);
CHECK_SIZE(s_area_flight_link, 4);
CHECK_SIZE(s_firing_area_path_links, 0x88);

/* One point in a firing position search, indexed within its flight group. */
struct s_flight_point_candidate
{
	short group_index;
	short point_index;
	short access_state; /* 0 until tested from the flight origin, then 1 for clear or 2 for blocked */
};

/* The search collects points here and passes them on to the flight path planner. */
struct s_flight_point_list
{
	enum { k_flight_point_cache_capacity = 30 };

	s_flight_point_candidate points[k_flight_point_cache_capacity];
	short point_count;
};
CHECK_SIZE(s_flight_point_candidate, 6);
CHECK_OFFSET(s_flight_point_candidate, access_state, 4);
CHECK_SIZE(s_flight_point_list, 0xb6);
CHECK_OFFSET(s_flight_point_list, point_count, 0xb4);

/* Tests the horizontal path from origin to the start of cover pose 1, 2 or 3, or the matching peek
   if peek is set. With actor_index NONE, tests cover_point itself. On success the optional outputs
   give the start point at cover_point's height, with origin's output_index, and the sector reached. */
bool __stdcall firing_position_find_cover_start(
	long actor_index, s_path_node_position const *origin, long sector_index, short pose_type,
	bool peek, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out);

/* Appends all points of each linked group once, regardless of which point the link names.
   Stops at capacity or at a group already present on entry.
   An invalid zone or area or a missing flight table adds nothing. */
void __fastcall path_collect_area_flight_points(
	s_flight_point_list *list, short zone_index, short area_index);

#endif
