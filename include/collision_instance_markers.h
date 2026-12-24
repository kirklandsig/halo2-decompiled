/* Two shapes through which the physics engine reaches the instances of the level's geometry in a cluster: the
   collection of all of them, and the marker that stands for a single one. */

#ifndef COLLISION_INSTANCE_MARKERS_H
#define COLLISION_INSTANCE_MARKERS_H
#include "havok_bsp_surface_keys.h"

/* The base of the shapes in this file. The queries that they do not support stop the program at a breakpoint
   instruction. */
struct c_havok_shape_collection_base : c_a
{
    virtual void *v3();

    static __forceinline __declspec(noreturn) void unsupported_query() { __asm { int 3 } __assume(0); }
};

/* what both shapes hold: a reference count of 1, a user value of 0 and the address of the level section */
struct c_marker_base : c_havok_shape_collection_base
{
    dword user_value;
    union
    {
        dword dc;
        dword level_section;
    };
    c_marker_base(dword other)
    {
        dc = other;
        reference_count = 1;
        user_value = 0;
    }
    void operator delete(void *block)
    {
        g_havok_memory_allocator->allocate((long)block, ((c_a *)block)->flags, 0x22);
    }
};

class c_collision_marker_callback;

// All instances of a cluster as one shape collection. create builds the marker of one instance in the memory
// of the caller.
struct c_marker_collection : c_marker_base
{
    dword cluster;
    c_marker_collection(dword value, dword other) : c_marker_base(other)
    {
        cluster = value;
    }
    virtual long v5() { return 2; }
    virtual void v6() { unsupported_query(); }
    virtual void v7() { __asm { int 3 } __assume(0); }
    virtual void v8() { __asm { int 3 } __assume(0); }
    virtual void v9() { __asm { int 3 } __assume(0); }
    virtual void v10() { __asm { int 3 } __assume(0); }
    virtual void v11() { __asm { int 3 } __assume(0); }
    virtual void v12() { __asm { int 3 } __assume(0); }
    struct c_marker_object;
    virtual c_marker_object *create(dword value, void *memory);
    virtual long v14(long unused) { return 0; }
};

// The marker of one instance. collision_marker_report_hit is the only query it answers.
struct c_marker_collection::c_marker_object : c_marker_base
{
    dword instance_index;
    c_marker_object(dword value, dword other) : c_marker_base(other)
    {
        instance_index = value;
    }

    virtual void *v3();
    virtual void slot_5() { unsupported_query(); }
    virtual void slot_6() { unsupported_query(); }
    virtual void slot_7() { unsupported_query(); }
    virtual void slot_8() { unsupported_query(); }
    virtual void collision_marker_report_hit(void const *query, void const *context, c_collision_marker_callback *callback);
};

#endif
