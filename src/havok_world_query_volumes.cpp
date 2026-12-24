// @flags /O2 /GL- /GX
// Havok (third-party physics library): adding an object to the world (the
// broad phase gives the pairs it begins, which are put in order and passed
// on; the world takes a reference to it and tells its listeners) and
// removing one (the same for the pairs it ends; the world lets go of it).
#include "placed_shape_312800.h"
#include "listener_world_315d20.h"

bool __cdecl havok_object_is_cache_resident(long value);
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *event);
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *event);

class c_havok_volume_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// the object as the world sees it: its slot 6 gives its bounds
class c_havok_world_query_volume : public c_havok_overlap_volume
{
public:
#if !GAME_BUILD // the whole game has these slots from the base class (c_havok_placed_query_shape.h)
	// Slots 0 through 4 come from the reference holder.
	virtual void slot_5() {}
	virtual void get_bounds(s_havok_query_volume_bounds *bounds) {}
#endif
};

// where an object is in the world's list, or -1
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
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_volume_disposer *)object)->destroy(1);
		}
	}
	int index = havok_world_find_volume(objects, object);
	objects.size--;
	objects.data[index] = objects.data[objects.size];
}
