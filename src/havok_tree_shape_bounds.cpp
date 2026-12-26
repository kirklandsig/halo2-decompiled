// @flags /O2 /GL-
// A tree shape asks its child collection for the bounds of the whole shape in the requested frame.
#include "havok_tree_shape.h"
#include "havok_query_transform.h"

struct c_havok_tree_child_bounds
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_bounds &bounds) const = 0;
};

// @retail 0x2df5d0
void c_havok_tree_shape::get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_bounds &bounds) const
{
    // The collection pointer at offset 0xc follows the four bytes of user data.
    (*(c_havok_tree_child_bounds * const *)(user_data + k_havok_tree_user_bytes))->get_bounds(transform, tolerance, bounds);
}
