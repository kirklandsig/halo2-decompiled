// @flags /O2 /GL-
// Havok (third-party physics library): forwards to a virtual method of
// the object held at offset 0x30.

#include "child_shape_2dbfc0.h"

struct c_havok_first_vertex_shape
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
void c_havok_swept_shape::get_first_vertex(__m128 *out) const
{
    ((c_havok_first_vertex_shape const *)child)->get_first_vertex(out);
}
