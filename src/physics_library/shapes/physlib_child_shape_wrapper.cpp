// @flags /O2 /Gr
// The destructor and the bounds of the shape that wraps one other shape, its child. The wrapper keeps a reference to
// its child and uses the child's bounds.
// Its ray queries are in physlib_child_wrapper_rays.cpp.
#include "base_definitions.h"
#include "physlib_object_base.h"
#include "physlib_reference.h"

#include "physlib_bsp_rigid_body.h"

// Gives back the reference to the child that the wrapper took when it was built.
// @retail 0x1c5910
c_physlib_child_shape_wrapper::~c_physlib_child_shape_wrapper()
{
	physlib_reference_remove(wrapped_shape);
}

// @retail 0x1c5970 deleting c_physlib_child_shape_wrapper

// Writes the child's bounding box to out using the supplied transform and tolerance.
void c_physlib_child_shape_wrapper::get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	((c_physlib_shape_ray_query const *)wrapped_shape)->bounds(transform, tolerance, out);
}
