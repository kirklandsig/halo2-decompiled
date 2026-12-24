// @flags /O2 /GL-
// Havok (third-party physics library): forwards to a virtual method of
// the object held at offset 0xc.
#include "havok_tree_shape.h"

struct c_havok_tree_child_bounds
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const = 0;
};

// @retail 0x2df5d0
void c_shape_library_base_a::get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const
{
    (*(c_havok_tree_child_bounds * const *)(user_data + 4))->get_bounds(transform, tolerance, bounds);
}
