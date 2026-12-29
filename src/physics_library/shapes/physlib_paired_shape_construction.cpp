// @flags /O2 /GL-
// Constructs a paired shape from a description. The first child supplies the bounds and screens
// contacts and casts for the second child, which also handles ray queries directly.

#include "allocated_shape_queries.h"
#include "paired_shape.h"

struct s_physlib_paired_shape_info : s_physlib_shape_description_header
{
	c_physlib_reference_counted *bounding_volume;
	c_physlib_reference_counted *child;
};

// Builds the shape from a description and adds one reference to each child.
// The constructor that takes two pointers takes over the caller's references instead.
// The destructor drops both references.
// @retail 0x2fe200
c_pair_shape::c_pair_shape(s_physlib_paired_shape_info const &info)
	: c_physlib_shape_base(info), bounding_volume(info.bounding_volume), child(info.child)
{
	child->reference_count++;
	bounding_volume->reference_count++;
}
