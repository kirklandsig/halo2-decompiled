#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "boundary_overlap_listener.h"
// @flags /O2 /arch:SSE /Gr

class c_contact_query_allocator
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void *allocate(long, long) = 0;
};

struct c_contact_query_bounds_info
{
    long filter;
    void *shape;
    long unknown08;
    s_havok_array properties;
    byte unknown18[8];
    hkVector4 lower, upper;
    c_contact_query_bounds_info();
    __forceinline ~c_contact_query_bounds_info()
    {
        if (!(properties.capacity_and_flags & 0x80000000))
            g_havok_memory_allocator->allocate((long)properties.data, (properties.capacity_and_flags & 0x7fffffff) * 8, 0x12);
    }
};

struct s_contact_body_view;
class c_contact_query_bounds_volume
{
public:
    c_contact_query_bounds_volume(c_contact_query_bounds_info const *);
    byte unknown00[0x80];
    s_contact_body_view **bodies;
    long count;
    byte unknown88[8];
    static void *operator new(size_t arg_0)
    {
        void *local_0 = ((c_contact_query_allocator *)g_havok_memory_allocator)->allocate(arg_0, 0x2c);
        ((c_havok_reference_counted *)local_0)->allocation_size = (word)arg_0;
        return local_0;
    }
};

class c_contact_query_world
{
public:
    void *add(void *);
    void remove(void *);
};

class c_havok_boundary_world_view
{
public:
    void havok_world_add_destruction_listener(void *arg_0);
};
#include "havok_volume_overlap_listeners.h"
PRIVATE __forceinline void havok_add_boundary_volume(c_havok_boundary_world_view *arg_0,
    c_havok_overlap_callbacks *arg_1, c_contact_query_bounds_info *arg_2)
{
    c_contact_query_bounds_volume *local_0 = new c_contact_query_bounds_volume(arg_2);
    ((c_havok_overlap_volume_view *)local_0)->havok_volume_add_overlap_listener(arg_1);
    local_0 = (c_contact_query_bounds_volume *)((c_contact_query_world *)arg_0)->add(local_0);
    havok_reference_remove((c_havok_reference_counted *)local_0);
}

// Monitors overlaps outside the world bounds and detaches itself when the world is removed.
// @retail 0x2784c0
c_havok_overlap_listener::c_havok_overlap_listener(c_havok_boundary_world_view *arg_0)
{
    reference_count++;
    world = arg_0;
    arg_0->havok_world_add_destruction_listener((c_havok_world_destruction_listener *)this);
    c_contact_query_bounds_info local_0;
    real *local_1 = (real *)world;
    local_0.lower.set(local_1[0x220 / 4], -100000000.0f, -100000000.0f);
    local_0.upper.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(arg_0, this, &local_0);
    local_0.lower.set(-100000000.0f, -100000000.0f, -100000000.0f);
    local_0.upper.set(local_1[0x210 / 4], 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(arg_0, this, &local_0);
    local_0.lower.set(-100000000.0f, -100000000.0f, -100000000.0f);
    local_0.upper.set(100000000.0f, local_1[0x214 / 4], 100000000.0f);
    havok_add_boundary_volume(arg_0, this, &local_0);
    local_0.lower.set(-100000000.0f, local_1[0x224 / 4], -100000000.0f);
    local_0.upper.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(arg_0, this, &local_0);
    local_0.lower.set(-100000000.0f, -100000000.0f, -100000000.0f);
    local_0.upper.set(100000000.0f, 100000000.0f, local_1[0x218 / 4]);
    havok_add_boundary_volume(arg_0, this, &local_0);
    local_0.lower.set(-100000000.0f, -100000000.0f, local_1[0x228 / 4]);
    local_0.upper.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(arg_0, this, &local_0);
}
