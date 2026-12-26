// @flags /O2 /GL-
// Havok (third-party physics library): how the points of a capsule lie in memory.

#include "physics_part_tables.h"

enum
{
	k_capsule_vertex_count = 2
};

// For a capsule kind holds the number of points, and stride is the number of bytes from one to the next.
struct s_havok_capsule_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_capsule_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

// Returns the vertex layout for the capsule's two endpoints.
// @retail 0x2ddca0
s_havok_capsule_vertex_layout c_physics_capsule_shape::get_descriptor() const
{
	return s_havok_capsule_vertex_layout(k_capsule_vertex_count, sizeof(__m128), false);
}
