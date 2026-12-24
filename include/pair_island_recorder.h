#ifndef PAIR_ISLAND_RECORDER_H
#define PAIR_ISLAND_RECORDER_H
// Havok (third-party physics library): the handler that is put on the collision dispatcher while a fixed
// entity is added to or removed from the world. It hands each pair that appears or ends to the simulation
// island of the other entity, and remembers which islands were touched so that they can be updated after.
#include "havok_referenced_objects.h"
#include "havok_pair_recorder.h"

// The handler's interface. It has no data of its own.
class c_havok_broadphase_pair_listener
{
public:
	virtual ~c_havok_broadphase_pair_listener() {}

	// Always gives back the size of the interface alone, whatever the size of the object is.
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_broadphase_pair_listener), 0x1c);
	}
	virtual void slot_1(void const *pair) = 0;
	virtual void slot_2(void const *pair) = 0;
};

struct s_havok_island_pending_additions;

// The islands touched so far, each listed once. The top bit of capacity_and_flags says that the array does
// not own its memory; the other bits are the capacity.
struct s_havok_recorded_island_array
{
	s_havok_island_pending_additions **data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_recorded_island_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_pending_additions *), 0x12);
		}
	}
};

// The recorder's data: the collidable of the entity that is added or removed, and the list of islands, which
// starts in the four places of storage and needs an allocation only beyond them.
class __declspec(novtable) c_havok_island_recorder_storage : public c_havok_broadphase_pair_listener
{
public:
	void *body;
	s_havok_recorded_island_array values;
	s_havok_island_pending_additions *storage[4];

	virtual ~c_havok_island_recorder_storage();
	c_havok_island_recorder_storage() {}
};

class c_havok_pair_island_recorder : public c_havok_island_recorder_storage
{
public:
	c_havok_pair_island_recorder(void *body_)
	{
		values.data = storage;
		values.size = 0;
		values.capacity_and_flags = 0x80000004;
		body = body_;
	}
	// slot_1 is called for each pair that is added and slot_2 for each pair that is removed. Both skip a pair
	// whose other entity is fixed too, because it has no island to tell.
	virtual void slot_1(void const *pair);
	virtual void slot_2(void const *pair);

};

#endif
