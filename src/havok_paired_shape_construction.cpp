// @flags /O2 /GL-
// A paired shape built from a description takes a reference to each child.
// The first child supplies the bounds and the second handles ray queries.

#include "allocated_shape_queries.h"
#include "paired_shape.h"

struct s_havok_paired_shape_info : s_havok_shape_description_header
{
	c_havok_reference_counted *bounding_volume;
	c_havok_reference_counted *child;
};

// The destructor drops both references. The constructor that takes two pointers skips these increments.
// @retail 0x2fe200
c_pair_shape::c_pair_shape(s_havok_paired_shape_info const &info)
	: c_havok_shape_base(info), bounding_volume(info.bounding_volume), child(info.child)
{
	child->reference_count++;
	bounding_volume->reference_count++;
}
