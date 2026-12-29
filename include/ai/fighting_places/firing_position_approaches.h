/* Tests whether an actor can reach the start of a cover animation and collects flight points
   linked to a firing area for the flight path planner. */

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

/* The side of its cover from which an actor looks out. It selects the cover or peek animation. */
enum e_cover_side
{
	_cover_side_none = 0,
	_cover_side_right = 1,
	_cover_side_left = 2,
	_cover_side_center = 3
};

/* The size of a mask with one bit per flight group. A search uses it to visit each group only once.
   Two dwords hold 64 groups. */
enum { k_flight_group_mask_words = 2 };

/* One ordered group of flight points (waypoints in the air) in the loaded part of the level
   (the structure BSP). Each firing area links to points in these groups. */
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

CHECK_SIZE(s_flight_group_descriptor, 8);
CHECK_OFFSET(s_flight_group_directory, groups, 0x44);

/* Reads the flight groups in the same memory as s_pathfinding_data (pathfinding_surfaces.h).
   The structure BSP's pathfinding data holds a single directory of flight groups. */
struct s_firing_position_flight_tables
{
	byte unknown00[0x6c];
	long flight_table_count;
	s_flight_group_directory *flight_tables;
};
CHECK_OFFSET(s_firing_position_flight_tables, flight_tables, 0x70);

/* One point in a firing position search, indexed within its flight group. */
struct s_flight_point_candidate
{
	short group_index;
	short point_index;
	short access_state; /* e_flight_point_access, tested from the flight origin */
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

/* Returns true if it finds a start for the cover animation that the actor can reach from origin.
   The start is where the actor must stand to begin the animation. It uses only the horizontal part of
   the animation's offset from cover_point. cover_direction is the horizontal unit vector
   that gives the animation's facing. sector_index identifies the patch of ground containing origin.
   pose_type must be right, left or center (e_cover_side). peek selects that side's peek animation.
   With actor_index NONE, it tests the path to cover_point itself.
   On success the optional outputs give the start point at cover_point's height,
   with origin's binding_index, and the sector reached. */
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
