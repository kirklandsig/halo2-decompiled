// @flags /O2 /GL-
// Havok (third-party physics library): forwards to a virtual method of
// the object held at offset 0xc.
#include "unknown_1eb350.h"

struct target_2df5d0
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const = 0;
};

// @retail 0x2df5d0
void c_shape_library_base_a::get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const
{
    (*(target_2df5d0 * const *)(field_8 + 4))->get_bounds(transform, tolerance, bounds);
}
