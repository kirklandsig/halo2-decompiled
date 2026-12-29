// @flags /O2 /arch:SSE /Gr
// Six volumes outside the physics world detect bodies that cross its bounds.
// Their shared listener marks the component that links the body to its object as outside the world.
// It requests deletion of the object unless the object belongs to a simulation entity on a
// distributed client. See havok_boundary_exit.cpp.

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
#include "havok_world.h"
#include "observed_query_volume.h"

#define k_havok_boundary_extent 100000000.0f

// This view of c_contact_query_bounds_volume allocates its block directly to match the original's code.
#define c_contact_query_boundary_volume_view c_contact_query_bounds_volume
class c_contact_query_boundary_volume_view
{
public:
	c_contact_query_boundary_volume_view(c_contact_query_bounds_info const *info);
	byte unknown00[0x90];
	static void *operator new(size_t size)
	{
		void *block = ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(size, k_havok_volume_allocation_tag);
		((c_havok_reference_counted *)block)->allocation_size = (word)size;
		return block;
	}
};
#undef c_contact_query_boundary_volume_view

// Creates a boundary volume, attaches its listener and adds it to the world.
// Adding a volume can report overlaps immediately, so the listener must be in place first.
// The world keeps its own reference to the volume.
PRIVATE __forceinline void havok_add_boundary_volume(c_havok_world_destruction_subscription *world,
	c_havok_overlap_callbacks *listener, c_contact_query_bounds_info *bounds)
{
	c_contact_query_bounds_volume *volume = new c_contact_query_bounds_volume(bounds);
	((c_havok_overlap_volume_view *)volume)->havok_volume_add_overlap_listener(listener);
	volume = (c_contact_query_bounds_volume *)((c_contact_query_world *)world)->add(volume);
	havok_reference_remove((c_havok_reference_counted *)volume);
}

// Registers the listener for world destruction and adds six boundary volumes that share it.
// Each box starts at one face of the broad phase bounds and extends outward.
// The listener detaches and drops its extra reference when the world is destroyed.
// @retail 0x2784c0
c_havok_overlap_listener::c_havok_overlap_listener(c_havok_world_destruction_subscription *owner_world)
{
	reference_count++;
	world = owner_world;
	owner_world->havok_world_add_destruction_listener((c_havok_world_removal_listener *)this);
	c_contact_query_bounds_info bounds;
	// The broad phase tracks boxes along the world axes. Each volume covers the
	// space beyond one face, out to the same limit on all three axes.
	c_havok_world const *world_fields = (c_havok_world const *)world;

	bounds.minimum.set(world_fields->broadphase_maximum.m128_f32[0], -k_havok_boundary_extent, -k_havok_boundary_extent);
	bounds.maximum.set(k_havok_boundary_extent, k_havok_boundary_extent, k_havok_boundary_extent);
	havok_add_boundary_volume(owner_world, this, &bounds);

	bounds.minimum.set(-k_havok_boundary_extent, -k_havok_boundary_extent, -k_havok_boundary_extent);
	bounds.maximum.set(world_fields->broadphase_minimum.m128_f32[0], k_havok_boundary_extent, k_havok_boundary_extent);
	havok_add_boundary_volume(owner_world, this, &bounds);

	bounds.minimum.set(-k_havok_boundary_extent, -k_havok_boundary_extent, -k_havok_boundary_extent);
	bounds.maximum.set(k_havok_boundary_extent, world_fields->broadphase_minimum.m128_f32[1], k_havok_boundary_extent);
	havok_add_boundary_volume(owner_world, this, &bounds);

	bounds.minimum.set(-k_havok_boundary_extent, world_fields->broadphase_maximum.m128_f32[1], -k_havok_boundary_extent);
	bounds.maximum.set(k_havok_boundary_extent, k_havok_boundary_extent, k_havok_boundary_extent);
	havok_add_boundary_volume(owner_world, this, &bounds);

	bounds.minimum.set(-k_havok_boundary_extent, -k_havok_boundary_extent, -k_havok_boundary_extent);
	bounds.maximum.set(k_havok_boundary_extent, k_havok_boundary_extent, world_fields->broadphase_minimum.m128_f32[2]);
	havok_add_boundary_volume(owner_world, this, &bounds);

	bounds.minimum.set(-k_havok_boundary_extent, -k_havok_boundary_extent, world_fields->broadphase_maximum.m128_f32[2]);
	bounds.maximum.set(k_havok_boundary_extent, k_havok_boundary_extent, k_havok_boundary_extent);
	havok_add_boundary_volume(owner_world, this, &bounds);
}
