// @flags /O2 /GL-
// Havok (third-party physics library): creating the shape that wraps one other shape from its description. It
// is one of the callbacks in g_havok_child_wrapper_callback_table.
#include "allocated_shape_queries.h"
#include "havok_bsp_rigid_body.h"

// the description of a wrapper: the user value of its base and the shape to wrap
struct s_havok_child_wrapper_info : s_havok_shape_description_header
{
	c_havok_referenced_object *child;
};

// Initializes the wrapper from the description and takes a reference to its child.
// Both views of the child put the reference count in the same place.
inline c_havok_child_shape_wrapper::c_havok_child_shape_wrapper(s_havok_child_wrapper_info const &description)
	: c_shape_query_base(description), wrapped_shape((c_havok_reference_counted *)description.child)
{
	wrapped_shape->reference_count++;
}

typedef c_havok_child_shape_wrapper c_havok_single_child_shape;

// Creates and returns a wrapper for the child in the description.
// The child must not be null. The wrapper takes a reference to it.
// @retail 0x2fc040
c_havok_single_child_shape *__cdecl havok_child_wrapper_create(s_havok_child_wrapper_info const &description)
{
	return new c_havok_single_child_shape(description);
}
