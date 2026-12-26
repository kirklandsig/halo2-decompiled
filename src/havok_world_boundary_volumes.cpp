// @flags /O2 /arch:SSE /Gr
// Six volumes outside the physics world detect bodies that cross its bounds.
// Their common listener marks the component as outside the world and requests deletion
// of its object unless the object is a client copy.

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "boundary_overlap_listener.h"
#include "havok_world_contact_events.h"

#include "havok_reference.h"
#include "havok_volume_overlap_listeners.h"
#include "havok_world_object_dispatch.h"
#include "havok_world_query_bounds.h"
#include "physics_allocator.h"

// This view of c_contact_query_bounds_volume allocates its block directly to match the original's code.
#define c_contact_query_boundary_volume_view c_contact_query_bounds_volume
class c_contact_query_boundary_volume_view
{
public:
    c_contact_query_boundary_volume_view(c_contact_query_bounds_info const *info);
    byte unknown00[0x90];
    static void *operator new(size_t size)
    {
        void *block = ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(size, 0x2c);
        ((c_havok_reference_counted *)block)->allocation_size = (word)size;
        return block;
    }
};
#undef c_contact_query_boundary_volume_view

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
