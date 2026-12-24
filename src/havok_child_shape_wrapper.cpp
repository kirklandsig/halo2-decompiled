// @flags /O2 /Gr
// Havok (third-party physics library): the destructor and the bounding box of the shape that wraps one other
// shape, its child. havok_child_wrapper_rays.cpp has its ray queries.
#include "base_definitions.h"
#include "havok_bsp_surface_keys.h"
#include "havok_reference.h"

#include "havok_bsp_rigid_body.h"

// Gives back the reference to the child that the wrapper took when it was built.
// @retail 0x1c5910
c_havok_child_shape_wrapper::~c_havok_child_shape_wrapper()
{
	havok_reference_remove(wrapped_shape);
}

// @retail 0x1c5970 deleting c_havok_child_shape_wrapper

// The wrapper has the bounding box of its child.
void c_havok_child_shape_wrapper::get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	((c_havok_shape_ray_query const *)wrapped_shape)->bounds(transform, tolerance, out);
}
