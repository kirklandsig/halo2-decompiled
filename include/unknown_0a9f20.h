/* UNKNOWN_0A9F20.H: a reference object (vtable 0x452c1c) over a base (vtable
   0x452c30) that frees itself to the allocator at 0x480118 with the size it
   keeps in its first word; several Havok classes derive from it, the capsule
   0x2de0a0 builds (vtable 0x455458) among them */
#pragma once

#include "globals.h"
#include <xmmintrin.h>

class c_sized_reference
{
public:
    /* built with one reference */
    c_sized_reference() { reference_count = 1; }
    virtual ~c_sized_reference() {}
    word flags;
    word reference_count;

    static void operator delete(void *block)
    {
        g_480118->allocate((long)block, ((c_sized_reference *)block)->flags, 0x10);
    }
};

class c_reference_a9f20 : public c_sized_reference
{
public:
    virtual ~c_reference_a9f20();
    virtual unsigned int v1(char *buffer, unsigned int size);
    virtual void v2(char const *name);
    virtual void *v3();
    virtual void v4(dword unused);
};

/* the reference object with a value of its own, zero when built */
class c_valued_reference : public c_reference_a9f20
{
public:
    c_valued_reference() : field_8(0) {}
    long field_8;
};

#if GAME_BUILD
/* the types of the capsule's table slots, as physics_part_tables.h names
   them */
struct transform_2de0f0;
struct bounds_2de0f0;
struct answer_2deda0;
struct segment_2deda0;
struct hit_2deda0;
struct body_2df110;
class collector_2df110;
struct descriptor_2ddca0;
#endif

/* a capsule between two points; destroying one runs only the reference
   object's destructor (0xdc370) */
class __declspec(align(16)) c_z_capsule_temp : public c_valued_reference
{
public:
    c_z_capsule_temp(void const *first, void const *second, real radius);
    virtual ~c_z_capsule_temp();
    real radius;
    /* the two points, the radius in the last lane of each */
    __m128 first_point;
    __m128 second_point;
#if GAME_BUILD
    /* retail's table 0x455458 has 16 slots: the destructor, the reference
       object's v1, v2 and v4, and the twelve below, which are the tag-placed
       segment's own (c_part_c, table 0x455500: the same entries in slots 1
       to 15). unknown_2de0a0.cpp defines them. The checker's build leaves
       them out, so nothing it compiles changes. */
    virtual void *v3();
    virtual long shape_kind() const { return 7; }
    virtual void get_bounds(transform_2de0f0 const &transform, float tolerance, bounds_2de0f0 &out) const;
    virtual float reach(__m128 const *direction) const;
    virtual answer_2deda0 cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const;
    virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const;
    virtual descriptor_2ddca0 get_descriptor() const;
    virtual long *get_vertex_storage(long index);
    virtual void get_support(__m128 const *direction, __m128 *out) const;
    virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
    virtual void get_first_vertex(__m128 *out) const;
    virtual long vertex_count() const { return 2; }
    /* retail's slot 0 (0x244930) frees with the shapes' tag, 0x22 */
    static void operator delete(void *block)
    {
        g_480118->allocate((long)block, ((c_sized_reference *)block)->flags, 0x22);
    }
#endif
};
