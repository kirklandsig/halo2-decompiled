// @flags /O2 /GL- /GX
// A physics shape list takes a reference to each nonnull child supplied in an array or description.
// The list starts with one reference. The array constructor sets its user value to zero.
// Null children leave slots the destructor still tries to release.
#include "physics_shape_list.h"

// Builds a list from the supplied child shapes without filter keys.
// Both constructors fill the child array through the storage view of the list.
// @retail 0x2fc320
c_physics_shape_list::c_physics_shape_list(c_physlib_reference_counted **shapes, long count) :
	c_shape_query_base(1, 0)
{
	((c_physlib_shape_list_storage *)this)->physlib_shape_list_set_children((c_physlib_referenced_object **)shapes,
		count, 0);
}

// Takes the list's user value from the description and pairs each child with the filter key at its index.
// If the counts of shapes and keys differ, each nonnull child gets the key zero.
// @retail 0x2fc390
c_physics_shape_list::c_physics_shape_list(s_physlib_shape_list_info const *description) :
	c_shape_query_base(description->shape_info)
{
	long filter_count = description->child_filters.size;
	c_physlib_referenced_object **first = description->child_shapes.data;
	long child_count = description->child_shapes.size;
	((c_physlib_shape_list_storage *)this)->physlib_shape_list_set_children(first, child_count,
		filter_count == child_count ? description->child_filters.data : 0);
}
