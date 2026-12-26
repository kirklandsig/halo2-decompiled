// @flags /O2 /GL-
// Havok (third-party physics library): how the points of a capsule lie in memory.

#include "physics_part_tables.h"

// Returns the vertex layout for the capsule's two endpoints.
// The capsule stores the endpoints itself, so uses_caller_storage is false.
// @retail 0x2ddca0
s_havok_shape_vertex_layout c_physics_capsule_shape::get_descriptor() const
{
	return s_havok_shape_vertex_layout(k_capsule_endpoint_count, sizeof(__m128), false);
}
