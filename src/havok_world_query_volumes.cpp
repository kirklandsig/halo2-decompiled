// @flags /O2 /GL- /GX
// When a query volume enters or leaves the world, the broad phase finds the overlaps
// that begin or end. The world sorts and dispatches those pairs before it tells its
// listeners about the volume.
#include "placed_query_shape.h"
#include "havok_event_listeners.h"

bool __cdecl havok_object_is_cache_resident(long value);
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *event);
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *event);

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
	virtual void slot_5() {}
	virtual void get_bounds(s_havok_query_volume_bounds *bounds) {}
#endif
};

// A missing volume gives an index of -1. Removal assumes the volume belongs to this world.
inline int havok_world_find_volume(s_havok_volumes const &objects, c_havok_overlap_volume const *object)
{
	for (int i = 0; i < objects.size; i++)
	{
		if (objects.data[i] == object)
		{
			return i;
		}
	}
	return -1;
}

class c_contact_query_world : public s_havok_volume_overlap_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};

// A placed shape needs the world's collision tolerance to compute its bounds. The world assigns
// the volume an ID before dispatching overlaps and takes a reference before notifying listeners.
// @retail 0x30e4b0
void *c_contact_query_world::add(void *volume)
{
	c_havok_world_query_volume *object = (c_havok_world_query_volume *)volume;
	object->owning_simulation = (long)this;
	s_havok_stack_pair_array added(broadphase_pair_capacity);
	s_havok_query_volume_bounds bounds;
	object->get_bounds(&bounds);
	s_havok_volume_collidable *collidable = (s_havok_volume_collidable *)&object->body.shape;
	s_havok_volume_broadphase_entry *handle = collidable;
	pair_finder->slot_1(handle, &bounds, &added);
	long id = next_id++;
	object->handle.object_id = id;
	if (added.size != 0)
	{
		havok_broadphase_prepare_pair_list(added.data, added.size);
		dispatcher->havok_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, pair_listener);
	}
	object->reference_count++;
	objects.append(object);
	havok_world_notify_volume_inserted((s_havok_event_listener_groups *)this, object);
	return object;
}

// Removal listeners still see the owning world. The world then releases its reference and
// fills the vacant slot with the last volume, so indices can change.
// @retail 0x30e5e0
void c_contact_query_world::remove(void *volume)
{
	c_havok_world_query_volume *object = (c_havok_world_query_volume *)volume;
	s_havok_stack_pair_array removed(broadphase_pair_capacity);
	s_havok_volume_collidable *collidable = (s_havok_volume_collidable *)&object->body.shape;
	s_havok_volume_broadphase_entry *handle = collidable;
	pair_finder->slot_3(handle, &removed);
	if (removed.size != 0)
	{
		havok_broadphase_prepare_pair_list(removed.data, removed.size);
		dispatcher->havok_broadphase_dispatch_pair_changes(0, 0, removed.data, removed.size, pair_listener);
	}
	havok_world_notify_volume_removed((s_havok_event_listener_groups *)this, object);
	object->owning_simulation = 0;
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
			((c_havok_volume_disposer *)object)->destroy(1);
		}
	}
	int index = havok_world_find_volume(objects, object);
	objects.size--;
	objects.data[index] = objects.data[objects.size];
}
