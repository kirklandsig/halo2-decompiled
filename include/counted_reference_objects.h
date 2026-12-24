/* The base classes of the reference counted objects of Havok (third-party physics library), and the capsule
   that is built on the stack for a single query. */
#ifndef COUNTED_REFERENCE_OBJECTS_H
#define COUNTED_REFERENCE_OBJECTS_H

#include "globals.h"
#include <xmmintrin.h>

/* An object with a reference count. Its first word after the table pointer is the size of its memory block,
   which it gives back to g_havok_memory_allocator with that size. */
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
        g_havok_memory_allocator->allocate((long)block, ((c_sized_reference *)block)->flags, 0x10);
    }
};

/* The numbered functions give the object its name and type. If bit 15 of the flags is set, the destructor
   takes the name away. */
class c_reference_object : public c_sized_reference
{
public:
    virtual ~c_reference_object();
    virtual unsigned int v1(char *buffer, unsigned int size);
    virtual void v2(char const *name);
    virtual void *v3();
    virtual void v4(dword unused);
};

/* a reference object with a value for its user, zero when built */
class c_valued_reference : public c_reference_object
{
public:
    c_valued_reference() : user_value(0) {}
    long user_value;
};

/* a capsule between two points; destroying one runs only the destructor of c_reference_object */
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
    /* The physics calls a shape through its function table, so the PC version declares the slots that
       follow those of the reference object. They do what the functions of the segment placed by a tag
       (c_part_c) do; havok_temporary_capsule.cpp defines them. */
    virtual void *v3();
    virtual long shape_kind() const { return 7; }
    virtual void get_bounds(struct s_havok_shape_transform const &transform, float tolerance, struct s_havok_shape_bounds &out) const;
    virtual float reach(__m128 const *direction) const;
    virtual struct s_havok_sphere_cast_answer cast_ray(struct s_havok_sphere_cast_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;
    virtual void collect_hit(void const *query, struct s_havok_hit_body_view const *body, class c_havok_ray_hit_collector *collector) const;
    virtual struct s_havok_capsule_vertex_layout get_descriptor() const;
    virtual long *get_vertex_storage(long index);
    virtual void get_support(__m128 const *direction, __m128 *out) const;
    virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
    virtual void get_first_vertex(__m128 *out) const;
    virtual long vertex_count() const { return 2; }
    /* the memory of a shape is freed with the tag 0x22 */
    static void operator delete(void *block)
    {
        g_havok_memory_allocator->allocate((long)block, ((c_sized_reference *)block)->flags, 0x22);
    }
#endif
};

#endif
