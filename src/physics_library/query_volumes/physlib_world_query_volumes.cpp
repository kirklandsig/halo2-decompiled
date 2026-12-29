// @flags /O2 /GL- /GX
// A query volume tracks bodies overlapping a box or shape. When it enters or leaves
// the world, the broad phase compares bounding boxes to find overlaps that begin or end.
// The world sorts and dispatches those pairs before it tells its listeners about the volume.
#include "placed_query_shape.h"
#include "physlib_event_listeners.h"
#include "physlib_reference.h"
#include "physlib_island_membership.h"
#include "physlib_world_membership_events.h"
#include "port_differences.h"

// A view of a query volume with its deleting destructor in virtual slot 0.
class c_physlib_volume_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// A query volume as the world adds it.
class c_physlib_world_query_volume : public c_physlib_overlap_volume
{
public:
	// These two slots report the volume's kind and bounds.
	// A kind of 0 identifies a box and 1 identifies a placed shape.
	// In the PC version c_physlib_overlap_volume has both slots.
	CONSOLE_ONLY(virtual long kind() { return 0; })
	CONSOLE_ONLY(virtual void get_bounds(s_physlib_query_volume_bounds *bounds) {})
};

// Returns the volume's index in the world list, or -1 if the volume is absent.
// Removal assumes the volume belongs to this world.
inline int physlib_world_find_volume(s_physlib_volumes const &volumes, c_physlib_overlap_volume const *object)
{
	for (int i = 0; i < volumes.size; i++)
	{
		if (volumes.data[i] == object)
		{
			return i;
		}
	}
	return NONE;
}

// This view of c_contact_query_world has the world's broad phase and its list of volumes.
#define c_contact_query_world_volumes_view c_contact_query_world
class c_contact_query_world_volumes_view : public s_physlib_volume_overlap_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};
#undef c_contact_query_world_volumes_view

// Adds a query volume to the world, reports its initial overlaps and returns the volume.
// The world assigns an ID before ordering pairs and takes a reference after overlap callbacks,
// before insertion listeners run.
// Both add and remove pass the broad phase the address of object->handle. They reach it by a cast of
// &object->body.shape to s_physlib_volume_collidable. Conversion to the second base of that record skips
// the shape header and gives the same address as &object->handle.
// @retail 0x30e4b0
void *c_contact_query_world::add(void *volume)
{
	c_physlib_world_query_volume *object = (c_physlib_world_query_volume *)volume;
	object->world = (long)this;
	s_physlib_stack_pair_array added(broadphase_pair_capacity);
	s_physlib_query_volume_bounds bounds;
	object->get_bounds(&bounds);
	// This form stands to match the original's code.
	s_physlib_volume_collidable *collidable = (s_physlib_volume_collidable *)&object->body.shape;
	s_physlib_volume_broadphase_entry *handle = collidable;
	pair_finder->physlib_sweep_add_box(handle, &bounds, &added);
	long id = next_id++;
	object->handle.object_id = id;
	if (added.size != 0)
	{
		physlib_broadphase_prepare_pair_list(added.data, added.size);
		dispatcher->physlib_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, collision_filter);
	}
	object->reference_count++;
	volumes.append(object);
	physlib_world_notify_volume_inserted((s_physlib_event_listener_groups *)this, object);
	return object;
}

// Takes a query volume out of the world and reports the overlaps that end. Removal listeners still see
// the owning world. The world then releases its reference and fills the vacant slot with the last
// volume, so indices can change.
// @retail 0x30e5e0
void c_contact_query_world::remove(void *volume)
{
	c_physlib_world_query_volume *object = (c_physlib_world_query_volume *)volume;
	s_physlib_stack_pair_array removed(broadphase_pair_capacity);
	// This form stands to match the original's code.
	s_physlib_volume_collidable *collidable = (s_physlib_volume_collidable *)&object->body.shape;
	s_physlib_volume_broadphase_entry *handle = collidable;
	pair_finder->physlib_sweep_remove_box(handle, &removed);
	if (removed.size != 0)
	{
		physlib_broadphase_prepare_pair_list(removed.data, removed.size);
		dispatcher->physlib_broadphase_dispatch_pair_changes(0, 0, removed.data, removed.size, collision_filter);
	}
	physlib_world_notify_volume_removed((s_physlib_event_listener_groups *)this, object);
	object->world = 0;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_physlib_volume_disposer *)object)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
	int index = physlib_world_find_volume(volumes, object);
	volumes.size--;
	volumes.data[index] = volumes.data[volumes.size];
}
