// @flags /O2 /GL- /GX
// A query volume tracks bodies overlapping a box or shape. When it enters or leaves
// the world, the broad phase compares bounding boxes to find overlaps that begin or end.
// The world sorts and dispatches those pairs before it tells its listeners about the volume.
#include "placed_query_shape.h"
#include "havok_event_listeners.h"
#include "havok_reference.h"
#include "havok_island_membership.h"
#include "havok_world_membership_events.h"

class c_havok_volume_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_world_query_volume : public c_havok_overlap_volume
{
public:
#if !GAME_BUILD
	// In the PC game, c_havok_overlap_volume supplies these slots so the world can ask any
	// volume for its bounds through slot 6. Slots 0 through 4 belong to the reference object.
	// Slot 5 tells a box (0) from a placed shape (1). Nothing in this file calls it.
	virtual long kind() { return 0; }
	virtual void get_bounds(s_havok_query_volume_bounds *bounds) {}
#endif
};

// Returns the volume's index in the world list, or -1 if the volume is absent.
// Removal assumes the volume belongs to this world.
inline int havok_world_find_volume(s_havok_volumes const &objects, c_havok_overlap_volume const *object)
{
	for (int i = 0; i < objects.size; i++)
	{
		if (objects.data[i] == object)
		{
			return i;
		}
	}
	return NONE;
}

// This view of c_contact_query_world has the world's broad phase and its list of volumes.
#define c_contact_query_world_volumes_view c_contact_query_world
class c_contact_query_world_volumes_view : public s_havok_volume_overlap_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};
#undef c_contact_query_world_volumes_view

// Adds a query volume to the world, reports its initial overlaps and returns the volume.
// The world assigns an ID before ordering pairs and takes a reference after overlap callbacks,
// before insertion listeners run.
// The broad phase uses object->handle immediately after the shape header.
// In both add and remove, the cast starts at the shape pointer. Conversion to
// the second base of s_havok_volume_collidable advances to that handle.
// @retail 0x30e4b0
void *c_contact_query_world::add(void *volume)
{
	c_havok_world_query_volume *object = (c_havok_world_query_volume *)volume;
	object->world = (long)this;
	s_havok_stack_pair_array added(broadphase_pair_capacity);
	s_havok_query_volume_bounds bounds;
	object->get_bounds(&bounds);
	// This form stands to match the original's code.
	s_havok_volume_collidable *collidable = (s_havok_volume_collidable *)&object->body.shape;
	s_havok_volume_broadphase_entry *handle = collidable;
	pair_finder->havok_sweep_add_box(handle, &bounds, &added);
	long id = next_id++;
	object->handle.object_id = id;
	if (added.size != 0)
	{
		havok_broadphase_prepare_pair_list(added.data, added.size);
		dispatcher->havok_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, pair_filter);
	}
	object->reference_count++;
	objects.append(object);
	havok_world_notify_volume_inserted((s_havok_event_listener_groups *)this, object);
	return object;
}

// Takes a query volume out of the world and reports the overlaps that end. Removal listeners still see
// the owning world. The world then releases its reference and fills the vacant slot with the last
// volume, so indices can change.
// @retail 0x30e5e0
void c_contact_query_world::remove(void *volume)
{
	c_havok_world_query_volume *object = (c_havok_world_query_volume *)volume;
	s_havok_stack_pair_array removed(broadphase_pair_capacity);
	// This form stands to match the original's code.
	s_havok_volume_collidable *collidable = (s_havok_volume_collidable *)&object->body.shape;
	s_havok_volume_broadphase_entry *handle = collidable;
	pair_finder->havok_sweep_remove_box(handle, &removed);
	if (removed.size != 0)
	{
		havok_broadphase_prepare_pair_list(removed.data, removed.size);
		dispatcher->havok_broadphase_dispatch_pair_changes(0, 0, removed.data, removed.size, pair_filter);
	}
	havok_world_notify_volume_removed((s_havok_event_listener_groups *)this, object);
	object->world = 0;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_havok_volume_disposer *)object)->destroy(k_havok_island_destructor_free_flag);
		}
	}
	int index = havok_world_find_volume(objects, object);
	objects.size--;
	objects.data[index] = objects.data[objects.size];
}
