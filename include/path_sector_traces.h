/* How far an actor can go in a straight line across sectors (patches of ground), which edge or obstacle blocks
   the way and which sector lies under a point. The line and plane test gives the signed multiplier
   along a direction to the crossing. */

#ifndef PATH_SECTOR_TRACES_H
#define PATH_SECTOR_TRACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "path.h"

struct s_path_node_position;
struct s_obstacle_list;

/* The trace records the blocking edge (0xffff for none) or obstacle (NONE for none) and its group.
   The sector comes from the center line at the reported distance. If the trace rejects the start,
   the sector and group stay NONE, both hit indices indicate no hit and distance stays at the
   requested distance. */
struct s_avoidance_trace
{
	real distance;
	long sector;
	long edge;
	short obstacle;
	short group;
};

struct s_collision_test_result;

/* Callers provide this storage for a sector trace. s_sector_trace_result below shows how
   to read the jump data. */
struct s_path_trace_result
{
	bool blocked;
	byte unknown01[3];
	point3f point;
	long sector_index;
	long edge_index;
	real distance;
	byte jump_transition_data[0x24 - 0x1c];
};
CHECK_OFFSET(s_path_trace_result, point, 4);

/* At a blocking edge, sector_index is the sector being left and point keeps the origin's height.
   Otherwise edge_index is 0xffff. A clear trace gives the requested end point and distance even
   if it reaches the target sector early. A target missed at the distance limit gives that end
   point but distance zero. A sector with no usable exit gives the requested end point and
   distance, with blocked set and sector_index still in that sector.
   jump_transition_distance is -0.1 if the first sector examined lacks +z. Otherwise it
   records the first entry across a jump edge (bit 9) into an examined sector without +z.
   With no transition, has_jump_transition is false and the distance stays at the largest real. */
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

CHECK_SIZE(s_path_trace_result, sizeof(s_sector_trace_result));
CHECK_OFFSET(s_path_trace_result, sector_index, offsetof(s_sector_trace_result, sector_index));
CHECK_OFFSET(s_path_trace_result, edge_index, offsetof(s_sector_trace_result, edge_index));

/* Traces across sectors and returns true for a blockage, missing exit or missed target.
   Follow direction from origin in sector_index up to distance or target_sector_index
   (NONE for no target). Use a unit direction for distances in world units.
   Test blockages up to 0.0001 past the limit. An optional location can exclude edges
   requiring clearance (bit 7). Farther out, only a missed target blocks the trace.
   Accept a crossing into the target less than 0.01 past the limit.
   A crossing over 0.1 behind the previous one or another clear crossing after 201
   crossings ends the trace as clear. So do null pathfinding, an invalid start sector,
   a start in the target or a horizontal direction component of length at most 0.00001. */
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance, s_path_location const *location,
	s_path_trace_result *trace);

/* Traces from position across sectors and returns true for a blockage, a missing exit or a target
   missed at the distance limit. sector_index and target_sector_index identify the start and target sectors.
   location holds an optional s_path_location address. */
inline bool path_trace_sectors(long sector_index, point3f const *unused, s_path_trace_result *result,
	s_pathfinding_data *pathfinding, point3f const *position, long target_sector_index,
	vector3f const *direction, real distance, long location)
{
	return path_trace_sectors(pathfinding, position, sector_index, target_sector_index, direction, distance,
		(s_path_location const *)location, result);
}

/* Traces from start in sector_index toward end in target_sector_index and returns true for a blockage,
   a missing exit or a target missed at the distance limit.
   Tests crossings using the stored x and y coordinates directly, ignoring object bindings.
   The result point keeps the start point's height.
   location is an s_path_location pointer passed as an integer, or 0. */
bool path_trace_horizontal_segment(
	s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long location, s_path_trace_result *trace);

/* Returns true and writes the signed multiplier of direction that takes point to the plane.
   If the absolute dot product with the plane normal is at most 0.01, returns false and leaves
   the output unchanged. */
bool __fastcall line_plane_intersection_parameter(
	point3f const *point, vector3f const *direction, plane3f const *plane, real *parameter);

/* Returns true for a missing start sector or a blocked route. Supply a unit direction.
   Unless skip_edge_checks is set, the start sector must face +z. Test the center
   and both sides, starting each side at the end of a sideways trace of one radius.
   A side hit counts only if the center or the path from the hit to the end is blocked.
   Obstacle tests run even with edge checks off. They skip ignored_obstacle and,
   with ignore_flagged, obstacles marked for omission on a retry (bit 0).
   Hits must precede distance, reduced by radius with stop_at_goal. A blocked center
   outside a specified target sector counts even at or beyond this limit.
   trace records the nearest qualifying hit. A blockage can have neither edge nor obstacle.
   Unless the start is rejected, the center line gives the sector at the reported distance. */
bool __stdcall avoidance_trace_clearance(
	s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles, short ignored_obstacle,
	point2f const *origin, long sector, long target_sector, point2f const *direction, real radius,
	real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged, s_path_location const *location,
	s_avoidance_trace *trace);

/* Returns true and writes the ending sector if the horizontal trace is clear. A distance below 0.0001,
   missing pathfinding data or an invalid start counts as clear and gives sector_index.
   A blockage returns false and leaves output_sector untouched. */
bool __fastcall path_find_reachable_sector(
	point3f const *origin, point3f const *target, long sector_index, long *output_sector);

/* Casts four units down along the supplied unit axis from half a unit above point.
   The sector lookup uses the ray start and returns a sector or NONE. collision holds the test result.
   Optional ground_point_out gets the hit in node coordinates when possible, otherwise in world space, or the original point on a miss. */
long __fastcall path_probe_ground_along_axis(
	vector3f const *up, point3f const *point, s_path_node_position *ground_point_out, s_collision_test_result *collision);

/* Returns the sector hit by a vertical ray or NONE. Casts four units down from half a unit
   above point. Optional output gets the hit even without a sector, or the original point
   on a miss. The last argument is ignored. */
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, s_pathfinding_data const *unused);

#endif
