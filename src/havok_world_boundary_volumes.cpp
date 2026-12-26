// @flags /O2 /arch:SSE /Gr
// Six volumes outside the physics world detect bodies that cross its bounds.
// Their common listener marks the component as outside the world and requests deletion
// of its object unless the object is a client copy.

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "boundary_overlap_listener.h"

class c_contact_query_allocator
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void *allocate_block(long, long) = 0;
};

// Game view of havok_bounds_description.h with hkVector4 corners and game property storage.
struct c_contact_query_bounds_info
{
    long collision_filter;
    void *collision_shape;
    byte broadphase_type;
    byte pad09[3];
    s_havok_array pairs;
    byte unknown18[8];
    hkVector4 minimum, maximum;
    c_contact_query_bounds_info();
    __forceinline ~c_contact_query_bounds_info()
    {
        if (!(pairs.capacity_and_flags & 0x80000000))
            g_havok_memory_allocator->release_block((long)pairs.data,
                (pairs.capacity_and_flags & 0x7fffffff) * 8, 0x12);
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
    static void *operator new(size_t size)
    {
        void *block = ((c_contact_query_allocator *)g_havok_memory_allocator)->allocate_block(size, 0x2c);
        ((c_havok_reference_counted *)block)->allocation_size = (word)size;
        return block;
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
    void havok_world_add_destruction_listener(void *listener);
};
#include "havok_volume_overlap_listeners.h"

// Adding a volume can report overlaps immediately, so the listener must be in place first.
// The world keeps its own reference to the volume.
PRIVATE __forceinline void havok_add_boundary_volume(c_havok_boundary_world_view *world,
    c_havok_overlap_callbacks *listener, c_contact_query_bounds_info *bounds)
{
    c_contact_query_bounds_volume *volume = new c_contact_query_bounds_volume(bounds);
    ((c_havok_overlap_volume_view *)volume)->havok_volume_add_overlap_listener(listener);
    volume = (c_contact_query_bounds_volume *)((c_contact_query_world *)world)->add(volume);
    havok_reference_remove((c_havok_reference_counted *)volume);
}

// Each box starts at one face of the broad phase bounds and extends outward.
// The listener detaches and drops its extra reference when the world is destroyed.
// @retail 0x2784c0
c_havok_overlap_listener::c_havok_overlap_listener(c_havok_boundary_world_view *owner_world)
{
    reference_count++;
    world = owner_world;
    owner_world->havok_world_add_destruction_listener((c_havok_world_destruction_listener *)this);
    c_contact_query_bounds_info bounds;
    // The world's minimum and maximum corners start at byte offsets 0x210 and 0x220.
    real *world_fields = (real *)world;
    bounds.minimum.set(world_fields[0x220 / 4], -100000000.0f, -100000000.0f);
    bounds.maximum.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(owner_world, this, &bounds);
    bounds.minimum.set(-100000000.0f, -100000000.0f, -100000000.0f);
    bounds.maximum.set(world_fields[0x210 / 4], 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(owner_world, this, &bounds);
    bounds.minimum.set(-100000000.0f, -100000000.0f, -100000000.0f);
    bounds.maximum.set(100000000.0f, world_fields[0x214 / 4], 100000000.0f);
    havok_add_boundary_volume(owner_world, this, &bounds);
    bounds.minimum.set(-100000000.0f, world_fields[0x224 / 4], -100000000.0f);
    bounds.maximum.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(owner_world, this, &bounds);
    bounds.minimum.set(-100000000.0f, -100000000.0f, -100000000.0f);
    bounds.maximum.set(100000000.0f, 100000000.0f, world_fields[0x218 / 4]);
    havok_add_boundary_volume(owner_world, this, &bounds);
    bounds.minimum.set(-100000000.0f, -100000000.0f, world_fields[0x228 / 4]);
    bounds.maximum.set(100000000.0f, 100000000.0f, 100000000.0f);
    havok_add_boundary_volume(owner_world, this, &bounds);
}
