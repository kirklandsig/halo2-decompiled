/* Path points: positions that can be relative to a node of a machine or another object, so that they move
   with it. Also the changes to and from the world and the distances between them. */

#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* When output_index is NONE, the point is in world space. Otherwise output_index selects the
   entry in g_path_node_bindings for the object node the point is relative to. */
struct s_path_node_position
{
	point3f point;
	short output_index;
};

real path_point_distance_squared(s_path_node_position const *a, s_path_node_position const *b);
inline real path_point_world_distance_squared(s_path_node_position const *a, point3f const *b);

real path_point_distance(s_path_node_position const *a, s_path_node_position const *b);
/* Both vectors are in world space and run from the first argument to the second. */
void path_point_vector_between(s_path_node_position const *a, s_path_node_position const *b, vector3f *out);
void path_point_vector_from_world(point3f const *b, s_path_node_position const *a, vector3f *out);

#endif
