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
   jump_transition_distance records the first crossing of an edge marked for a jump transition
   (bit 9) into a sector without the +z flag. It is -0.1 if the first sector examined lacks
   the +z flag and stays at the largest real if the trace records no transition. */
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

/* Traces across sectors and returns true for a blockage, a missing exit or a target missed
   at the distance limit. Start at origin in sector_index and follow direction up to distance
   or until the trace reaches target_sector_index (NONE for no target).
   Two tolerances apply at the limit. A crossing up to 0.0001 units beyond it is still tested
   for a blockage like any other. Farther out, a trace with no target ends as clear.
   With a target, the trace ends as clear only if the crossing enters the target sector
   less than 0.01 units beyond the limit. Otherwise it reports a missed target.
   An optional location can rule out edges that require clearance (bit 7).
   A crossing more than 0.1 units behind the previous one or another clear crossing
   after 201 crossings ends the trace as clear.
   The trace is clear if pathfinding is null, the start sector is invalid
   or the horizontal component of direction has length at most 0.00001. */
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

/* Returns true for a missing start sector or a blocked route. Unless skip_edge_checks is set,
   the starting sector must face upward along +z. The trace then tests the center and both sides.
   Each side starts one radius from the center or closer if an edge blocks the way there.
   A side hit counts only if the center or the way from the hit to the end is blocked.
   Obstacle tests still run with edge checks off. They skip ignored_obstacle and, with
   ignore_flagged, obstacles marked as safe to ignore on a retry (bit 0).
   stop_at_goal discounts the last radius except for a blocked center outside the requested sector.
   trace records the nearest obstruction when there is one. A blocked result can have neither
   an edge nor an obstacle. Unless the start is rejected, the sector comes from the center line
   at the reported distance. */
bool __stdcall avoidance_trace_clearance(
	s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles, short ignored_obstacle,
	point2f const *origin, long sector, long target_sector, point2f const *direction, real radius,
	real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged, s_path_location const *location,
	s_avoidance_trace *trace);

/* Returns true and writes the ending sector if the horizontal trace is clear.
   A negligible horizontal distance leaves the actor in sector_index. A blocked trace leaves
   output_sector untouched. */
bool __fastcall path_find_reachable_sector(
	point3f const *origin, point3f const *target, long sector_index, long *output_sector);

/* Casts four units down from half a unit above point along the supplied axis. Uses the ray start
   for the sector lookup and returns the sector or NONE. collision holds the collision test result.
   If supplied, ground_point_out receives the hit as an s_path_node_position relative to the object's node
   when possible, otherwise in world space. On a miss it receives the original point. */
long __fastcall path_probe_ground_along_axis(
	vector3f const *up, point3f const *point, s_path_node_position *ground_point_out, s_collision_test_result *collision);

/* Returns the sector below point or NONE. Casts four units down from half a unit above point
   along the world's vertical axis. The optional output receives the path point for the hit,
   or the original point on a miss. The last argument is ignored. */
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, s_pathfinding_data const *unused);

#endif
