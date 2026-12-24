/* Questions about an object: the matrix of a node, whether it is hidden, where it is, how fast it moves. */
#ifndef OBJECT_QUERIES_H
#define OBJECT_QUERIES_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Where an object is in the level: its leaf and cluster, and the structure bsp they belong to. */
struct s_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

transform4x3f *object_node_transform(long object_index, short node_index);
bool object_or_parent_hidden(long object_index);
s_location *object_get_root_location(long object_index, s_location *location);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);

#endif
