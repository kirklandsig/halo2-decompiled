/* Path points: positions that can be relative to a node of a machine or another object, so that they move
   with it. Also the changes to and from the world and the distances between them. */

#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* A point, in the world when output_index is NONE, otherwise relative to the object node that the entry
   output_index of g_path_node_bindings names. */
struct s_path_node_position
{
	point3f point;
	short output_index;
};

bool path_node_point_to_world(short output_index, point3f const *point, point3f *out);
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out);
real path_point_distance_squared(s_path_node_position const *a, s_path_node_position const *b);
inline real path_point_world_distance_squared(s_path_node_position const *a, point3f const *b);
/* the change to world space and back, for points (path_node_point_to_world above) and vectors */
bool path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out);
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out);
bool path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out);
/* the distance between two points, and the vectors between them */
real path_point_distance(s_path_node_position const *a, s_path_node_position const *b);
real path_point_world_distance(s_path_node_position const *a, point3f const *b);
void path_point_vector_between(s_path_node_position const *a, s_path_node_position const *b, vector3f *out);
void path_point_vector_from_world(point3f const *b, s_path_node_position const *a, vector3f *out);

#endif
