/* Traces along a straight line across the sectors of the pathfinding data (src/path_sector_traces.cpp). */

#ifndef PATH_SECTOR_TRACES_H
#define PATH_SECTOR_TRACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "path.h"

/* where a sector trace stops (0x24 bytes) */
struct s_path_trace_result
{
	long blocked;
	point3f point;
	byte sector_and_edge_indices[8];
	real distance;
	byte unknown1c[8];
};

/* The same with its fields named. edge_index is 0xffff when the trace does not stop at an edge.
   jump_transition_distance is how far along the trace first enters a sector that does not face straight up,
   over an edge with bit 9 of its flags set. It is -0.1 when the trace starts in such a sector, and the
   largest real when it never enters one. */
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
   target_sector_index (NONE for no target). True when something is in the way. */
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

#endif
