// @flags /O2 /GL-
// A transform shape copies its placement from the description and retains the child for later queries.
// The macro at the end defines the other virtual methods when GAME_BUILD is set. They call the methods of
// c_physics_transform_shape. The destructor calls the one of c_child_transform.

#include "physlib_transform_shape.h"
#include "physlib_shape_method_bodies.h"

// @retail 0x2dec70
c_physlib_transform_shape::c_physlib_transform_shape(s_physlib_transform_shape_input const &info) : c_physlib_shape_base(info)
{
	transform[0] = info.transform[0];
	transform[1] = info.transform[1];
	transform[2] = info.transform[2];
	transform[3] = info.transform[3];
	child = info.child;
	child->reference_count++;
}

DEFINE_PHYSLIB_TRANSFORM_SHAPE_METHODS(c_physlib_transform_shape)
