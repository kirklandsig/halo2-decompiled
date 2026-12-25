/* Traces along a straight line across the sectors of the pathfinding data (src/path_sector_traces.cpp). */

#ifndef PATH_SECTOR_TRACES_H
#define PATH_SECTOR_TRACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "path.h"

/* The trace stores its stopping point and distance in this 0x24-byte result. */
struct s_path_trace_result
{
	long blocked;
	point3f point;
	byte sector_and_edge_indices[8];
	real distance;
	byte unknown1c[8];
};

/* The trace writes only the first byte of blocked in s_path_trace_result. This view names the
   fields it writes. edge_index is 0xffff when the trace does not stop at an edge.
   jump_transition_distance records the first crossing of an edge with bit 9 set into a sector
   without the +z flag. It is -0.1 if the first sector examined lacks that flag and stays at the
   largest real if the trace records no transition. */
struct s_sector_trace_result
{
	bool blocked;
	byte unknown01[3];
	point3f point;
	long sector_index;
	long edge_index;
	real distance;
	bool has_jump_transition;
	byte unknown1d[3];
	real jump_transition_distance;
};

/* Traces from origin, which lies in sector_index, along direction up to distance or until it reaches
   target_sector_index (NONE for no target). Returns true for a blockage, including a target missed
   at the distance limit. The trace is clear if pathfinding is null, the start sector is invalid
   or the horizontal component of direction has length at most 0.00001. */
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance, s_path_location const *location,
	s_path_trace_result *trace);

/* The same trace with the parameters in another order, which some callers use: the start sector first,
   a point that is not used, the result, then the rest. */
inline bool path_trace_sectors(long node_index, point3f const *unused, s_path_trace_result *result,
	s_pathfinding_data *pathfinding, point3f const *position, long target_node_index,
	vector3f const *direction, real distance, long location)
{
	return path_trace_sectors(pathfinding, position, node_index, target_node_index, direction, distance,
		(s_path_location const *)location, result);
}

struct s_path_node_position;

/* Traces from start (in sector_index) toward end (in target_sector_index) and ignores their heights.
   location is an s_path_location pointer passed as an integer, or 0. */
bool path_trace_horizontal_segment(s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long location, s_path_trace_result *trace);

struct s_obstacle_list;
struct s_avoidance_trace;
struct s_collision_test_result;

/* Returns false if the absolute dot product with the plane normal is at most 0.01. */
bool __fastcall line_plane_intersection_parameter(
	point3f const *point, vector3f const *direction, plane3f const *plane, real *distance);

/* Finds the nearest blocking edge or obstacle across the width of the route. */
bool __stdcall avoidance_trace_clearance(
	s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles, short ignored_obstacle,
	point2f const *origin, long sector, long target_sector, point2f const *direction, real radius,
	real distance, bool first, bool stop_at_goal, bool ignore_flagged, s_path_location const *location,
	s_avoidance_trace *trace);

/* Whether nothing is in the way to the target along the ground plane. output_sector then gets the sector
   that the way ends in. */
bool __fastcall path_find_reachable_sector(
	point3f const *origin, point3f const *target, long sector_index, long *output_sector);

long __fastcall path_probe_ground_along_axis(
	vector3f const *up, point3f const *point, long *unknown, s_collision_test_result *collision);
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, long unused);

#endif
