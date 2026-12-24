// @flags /O2 /GL- /GX
// Havok (third-party physics library): the two constructors of a list of
// shapes: from an array of shapes, and from a description holding the
// shapes and, when there are as many, a second array paired with them.
#include "physics_shape_list.h"

// @retail 0x2fc320
c_physics_shape_list::c_physics_shape_list(c_havok_reference_counted **shapes, long count) :
	c_shape_query_base(1, 0)
{
	((class_2fc200 *)this)->function_2fc2a0((referenced_2d88a0 **)shapes, count, 0);
}

// @retail 0x2fc390
c_physics_shape_list::c_physics_shape_list(lists_2fc200 const *lists) :
	c_shape_query_base(lists->shape_info)
{
	long second_size = lists->field_10.size;
	referenced_2d88a0 **first = lists->field_4.data;
	long count = lists->field_4.size;
	((class_2fc200 *)this)->function_2fc2a0(first, count, second_size == count ? lists->field_10.data : 0);
}
