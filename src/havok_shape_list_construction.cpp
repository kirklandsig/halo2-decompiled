// @flags /O2 /GL- /GX
// Havok (third-party physics library): the two constructors of a list of
// shapes: from an array of shapes, and from a description holding the
// shapes and, when there are as many, a second array paired with them.
#include "physics_shape_list.h"

// @retail 0x2fc320
c_physics_shape_list::c_physics_shape_list(c_havok_reference_counted **shapes, long count) :
	c_shape_query_base(1, 0)
{
	((c_havok_shape_list_storage *)this)->havok_shape_list_set_children((c_havok_referenced_object **)shapes, count, 0);
}

// @retail 0x2fc390
c_physics_shape_list::c_physics_shape_list(s_havok_shape_list_info const *lists) :
	c_shape_query_base(lists->shape_info)
{
	long second_size = lists->child_filters.size;
	c_havok_referenced_object **first = lists->child_shapes.data;
	long count = lists->child_shapes.size;
	((c_havok_shape_list_storage *)this)->havok_shape_list_set_children(first, count, second_size == count ? lists->child_filters.data : 0);
}
