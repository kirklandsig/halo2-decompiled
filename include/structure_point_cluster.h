/* Finds the cluster of the level just above a point, for the ai's choice of positions. */

#ifndef STRUCTURE_POINT_CLUSTER_H
#define STRUCTURE_POINT_CLUSTER_H

struct s_match_globals;
union point3f;

short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);

#endif
