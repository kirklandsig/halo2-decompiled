#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* a point, either in the world or (output_index not NONE) relative to the
   node of an object that an output entry of g_path_node_bindings names */
struct s_path_node_position
{
	point3f point;
	short output_index;
};

bool path_node_point_to_world(short output_index, point3f const *point, point3f *out);
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out);
real path_point_distance_squared(s_path_node_position const *a, s_path_node_position const *b);
inline real path_point_world_distance_squared(s_path_node_position const *a, point3f const *b);
/* to world space (2104b0 points, 2105b0 vectors) and back (210690, 210770) */
bool path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out);
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out);
bool path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out);
/* the distance between two points, and the vectors between them */
real path_point_distance(s_path_node_position const *a, s_path_node_position const *b);
real path_point_world_distance(s_path_node_position const *a, point3f const *b);
void path_point_vector_between(s_path_node_position const *a, s_path_node_position const *b, vector3f *out);
void path_point_vector_from_world(point3f const *b, s_path_node_position const *a, vector3f *out);

#endif
