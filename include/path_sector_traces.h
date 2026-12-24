/* PATH_SECTOR_TRACES.H: traces across the sectors of the pathfinding data
   (src/path_sector_traces.cpp) */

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

/* the same, with its fields named */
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

/* traces along direction from origin, from sector_index across the sectors'
   edges up to distance, or until it reaches target_sector_index */
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance, s_path_location const *location,
	s_path_trace_result *trace);

/* the order the sources written before path_trace_sectors call it in (its node index
   first, an unused point, the result, then the rest); they can call the
   function above directly instead and drop this */
inline bool path_trace_sectors(long node_index, point3f const *unused, s_path_trace_result *result,
	s_pathfinding_data *pathfinding, point3f const *position, long target_node_index,
	vector3f const *direction, real distance, long location)
{
	return path_trace_sectors(pathfinding, position, node_index, target_node_index, direction, distance,
		(s_path_location const *)location, result);
}

struct s_path_node_position;

/* traces from start (in sector_index) toward end (in target_sector_index) */
bool path_trace_horizontal_segment(s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long location, s_path_trace_result *trace);

#endif
