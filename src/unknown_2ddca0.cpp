// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "physics_part_tables.h"

struct descriptor_2ddca0
{
	long kind;
	bool flag;
	long stride;

	descriptor_2ddca0(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

// @retail 0x2ddca0
descriptor_2ddca0 c_part_c::get_descriptor() const
{
	return descriptor_2ddca0(2, 0x10, false);
}
