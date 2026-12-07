// @flags /O2 /GL-
// Havok (third-party physics library): two methods that forward to virtual
// methods of the object held at offset 0x30.

#include "child_shape_2dbfc0.h"

struct target_2dbef0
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
    virtual long forwarded_a() = 0;
    virtual long forwarded_b() = 0;
};

// @retail 0x2dbef0
long c_2dbfc0::get_descriptor()
{
    return ((target_2dbef0 *)child)->forwarded_a();
}

// @retail 0x2dbf00
long c_2dbfc0::get_vertices()
{
    return ((target_2dbef0 *)child)->forwarded_b();
}
