// @flags /O2 /GL-
// A tree shape asks its child collection for the bounds of the whole shape in the requested frame.
#include "havok_tree_shape.h"
#include "havok_query_transform.h"

// This view of the child collection has only its bounds method. The other names hold the places of the six
// methods that every shape has before it.
struct c_havok_tree_child_bounds
{
    virtual void destructor_slot() = 0;
    virtual void copy_name_slot() = 0;
    virtual void set_name_slot() = 0;
    virtual void get_type_descriptor_slot() = 0;
    virtual void add_referenced_object_slot() = 0;
    virtual void shape_kind_slot() = 0;
    virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_bounds &bounds) const = 0;
};

// @retail 0x2df5d0
void c_havok_tree_shape::get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_bounds &bounds) const
{
    // This reads c_shape_reference::child, the pointer at offset 0xc just past the four bytes of user data.
    (*(c_havok_tree_child_bounds * const *)(user_data + k_havok_tree_user_bytes))->get_bounds(transform, tolerance, bounds);
}
