// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "physics_part_tables.h"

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

// @retail 0x2ddca0
s_havok_capsule_vertex_layout c_part_c::get_descriptor() const
{
	return s_havok_capsule_vertex_layout(2, 0x10, false);
}
