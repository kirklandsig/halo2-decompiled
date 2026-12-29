// @flags /O2 /GL-
// A tree shape asks its child collection for the bounds of the whole shape in the requested frame.
#include "physlib_tree_shape.h"
#include "physlib_query_transform.h"

// This view of the child collection has only its bounds method. The other names hold the places of the six
// methods that every shape has before it.
struct c_physlib_tree_child_bounds
{
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void shape_kind_slot() = 0;
	virtual void get_bounds(s_physlib_bounds_transform const &transform, float tolerance, s_physlib_bounds &bounds) const = 0;
};

// Writes the bounds of the entire collection, including the supplied tolerance.
// @retail 0x2df5d0
void c_physlib_tree_shape::get_bounds(s_physlib_bounds_transform const &transform, float tolerance, s_physlib_bounds &bounds) const
{
	((c_physlib_tree_child_bounds const *)child)->get_bounds(transform, tolerance, bounds);
}
