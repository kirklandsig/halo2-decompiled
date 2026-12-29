/* How far an actor can go in a straight line across sectors (patches of ground), which edge or obstacle blocks
   the way and which sector lies under a point. The line and plane test gives the signed multiplier
   along a direction to the crossing.
   Start at path_trace_sectors for a single line or at avoidance_trace_clearance for the whole width of an actor. */

#ifndef PATH_SECTOR_TRACES_H
#define PATH_SECTOR_TRACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "path.h"

struct s_path_node_position;
struct s_obstacle_list;

/* What avoidance_trace_clearance found: how far the way is clear and what blocks it there.
   Without a blocking edge, edge is k_pathfinding_invalid_index. Without a blocking obstacle, obstacle and
   group are NONE. sector lies under the center line at the reported distance.
   A rejected start leaves sector, obstacle and group at NONE, edge at k_pathfinding_invalid_index
   and distance as requested. */
struct s_avoidance_trace
{
	real distance;
	long sector;
	long edge;
	short obstacle; /* index in the obstacle list */
	short group; /* NONE if ungrouped. Otherwise the group connected by contact or overlap after expansion. */
};

struct s_collision_test_result;

/* How a sector trace ended. sector_index is the last sector reached. edge_index is the edge that blocked the
   way, or k_pathfinding_invalid_index if no edge did. The end decides point and distance:
   - At a blocking edge they give the crossing, at the origin's height.
   - A clear trace gives the requested end point and distance, even if it reaches the target sector early.
   - A target missed at the distance limit gives the requested end point but distance zero, with blocked set.
   - A sector without a usable exit gives the requested end point and distance, with blocked set.
   jump_transition_distance tells where the trace first crossed an edge with k_pathfinding_edge_jump_transition_flag
   into a sector that does not face +z. It is -0.1 if the first sector examined does not face +z.
   A target accepted more than 0.0001 past the distance limit is not examined.
   With no such entry, has_jump_transition is false and the distance stays at the largest real. */
struct s_path_trace_result
{
	bool blocked;
	byte padding_after_blocked[3];
	point3f point;
	long sector_index;
	long edge_index;
	real distance;
	bool has_jump_transition;
	byte padding_after_has_jump_transition[3];
	real jump_transition_distance;
};
CHECK_SIZE(s_path_trace_result, 0x24);
CHECK_OFFSET(s_path_trace_result, point, 0x4);
CHECK_OFFSET(s_path_trace_result, sector_index, 0x10);
CHECK_OFFSET(s_path_trace_result, edge_index, 0x14);
CHECK_OFFSET(s_path_trace_result, jump_transition_distance, 0x20);

/* Traces a line across sectors and returns true for a blockage, a sector without an exit or a missed target.
   The line runs from origin in sector_index along direction, up to distance or target_sector_index (NONE for
   no target). distance multiplies direction, which the trace does not normalize, so only a unit direction
   gives world units.
   An edge blocks the way if no walkable, unbroken sector lies beyond it. With the optional link_exclusions, an
   edge that has k_pathfinding_edge_requires_clearance_flag also blocks it if this attempt leaves out its saved
   link. Edges count up to 0.0001 past the limit. Farther out, only a missed target blocks the trace.
   A crossing into the target more than 0.0001 but less than 0.01 past the limit reaches it even if it is closed.
   The trace skips a clear crossing back into the sector it came from. A crossing over 0.1 behind the
   previous one ends it as clear, and so does another clear crossing after 201 crossings.
   Null pathfinding, an invalid start sector, a start in the target or a horizontal direction component of
   length at most 0.00001 also count as clear. */
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance,
	s_path_link_exclusions const *link_exclusions, s_path_trace_result *trace);

/* Makes the same trace for callers that pass the arguments in this order and returns the same.
   position is the origin. link_exclusions is the address of the record, or 0. unused is not read. */
inline bool path_trace_sectors(long sector_index, point3f const *unused, s_path_trace_result *result,
	s_pathfinding_data *pathfinding, point3f const *position, long target_sector_index,
	vector3f const *direction, real distance, long link_exclusions)
{
	return path_trace_sectors(pathfinding, position, sector_index, target_sector_index, direction, distance,
		(s_path_link_exclusions const *)link_exclusions, result);
}

/* Traces from start in sector_index toward end in target_sector_index and returns true for a blockage,
   a missing exit or a target missed at the distance limit.
   Tests crossings using the stored x and y coordinates directly, ignoring object bindings.
   The result point keeps the start point's height.
   link_exclusions is the address of an s_path_link_exclusions, passed as an integer, or 0. */
bool path_trace_horizontal_segment(
	s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long link_exclusions, s_path_trace_result *trace);

/* Returns true and writes the signed multiplier of direction that takes point to the plane.
   If the absolute dot product with the plane normal is at most 0.01, returns false and leaves
   the output unchanged. */
bool __fastcall line_plane_intersection_parameter(
	point3f const *point, vector3f const *direction, plane3f const *plane, real *parameter);

/* Returns true if something blocks the way of an actor with this radius, or if the start is rejected.
   A start sector of NONE or k_pathfinding_invalid_index is rejected even with edge checks off.
   direction must have unit length. trace records the nearest hit that counts. A blockage can have neither
   edge nor obstacle, such as a missed target.
   A hit counts if it comes before the limit: distance, less radius if stop_at_goal is set.
   Edges are tested unless skip_edge_checks is set. The start sector must then face +z. The center line is
   traced to target_sector (NONE for no target). With a target, a blockage outside it counts even past the
   limit. Each side starts where a sideways trace of one radius ends, which ignores link_exclusions. A side hit
   counts only if the center trace was blocked at any distance or the way from the hit to the end is blocked.
   After the start passes, obstacles are tested even with edge checks off, unless obstacles is NULL.
   ignored_obstacle and those whose center is not ahead are skipped. ignore_flagged also skips those
   with k_obstacle_flag_ignore_on_retry. */
bool __stdcall avoidance_trace_clearance(
	s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles, short ignored_obstacle,
	point2f const *origin, long sector, long target_sector, point2f const *direction, real radius,
	real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged,
	s_path_link_exclusions const *link_exclusions, s_avoidance_trace *trace);

/* Finds the sector at the end of a horizontal line from origin to target. Returns true and writes the sector
   if the way is clear. A distance below 0.0001, missing pathfinding data or an invalid start counts as clear
   and gives sector_index. A blockage returns false and leaves output_sector untouched. */
bool __fastcall path_find_reachable_sector(
	point3f const *origin, point3f const *target, long sector_index, long *output_sector);

/* Finds the ground under a point and returns its sector, or NONE for a miss or a hit without a sector.
   The ray starts half a unit from point along up, which must have unit length, and runs back four units.
   On the level structure itself, the start of the ray picks the sector within the surface, not the hit.
   collision receives the test result. The optional ground_point_out gets the hit in the coordinates of the
   object's node if possible, otherwise in world space, or the original point on a miss. */
long __fastcall path_probe_ground_along_axis(
	vector3f const *up, point3f const *point, s_path_node_position *ground_point_out, s_collision_test_result *collision);

/* Returns the sector under a point, or NONE for a miss or a hit without a sector. The ray runs four units
   straight down from half a unit above point, so the hit can lie a little above the point.
   The optional output gets the hit even without a sector, or the original point on a miss.
   The last argument is ignored. */
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, s_pathfinding_data const *unused);

#endif
