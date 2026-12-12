// @flags /O2 /GL-
// Havok (third-party physics library): forwards to a virtual method of
// the object held at offset 0x30.

#include "child_shape_2dbfc0.h"

struct target_2dbd30
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void v6() = 0;
    virtual void v7() = 0;
    virtual void v8() = 0;
    virtual void v9() = 0;
    virtual void v10() = 0;
    virtual void v11() = 0;
    virtual void v12() = 0;
    virtual void v13() = 0;
    virtual void get_first_vertex(__m128 *out) const = 0;
};

// @retail 0x2dbd30
void c_2dbfc0::get_first_vertex(__m128 *out) const
{
    ((target_2dbd30 const *)child)->get_first_vertex(out);
}
