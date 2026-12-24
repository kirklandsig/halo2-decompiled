// @flags /O2 /GL-
// Havok (third-party physics library): creating, from a description, an
// object holding a value and a reference to a child object.
#include "allocated_shape_queries.h"
#include "havok_bsp_rigid_body.h"

struct s_havok_child_wrapper_info : s_havok_shape_description_header
{
	c_havok_referenced_object *child;
};

inline c_havok_child_shape_wrapper::c_havok_child_shape_wrapper(s_havok_child_wrapper_info const &info)
	: c_shape_query_base(info), wrapped_shape((c_havok_reference_counted *)info.child)
{
	wrapped_shape->reference_count++;
}

typedef c_havok_child_shape_wrapper c_havok_single_child_shape;

// Creates a shape wrapper from a description and retains its child.
// @retail 0x2fc040
c_havok_single_child_shape *__cdecl havok_child_wrapper_create(s_havok_child_wrapper_info const &info)
{
	return new c_havok_single_child_shape(info);
}
