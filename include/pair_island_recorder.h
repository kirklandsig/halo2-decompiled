/* When a fixed body enters or leaves the world, Havok queues each change of overlap on the other
   body's simulation island. The dispatcher records the islands that need updating. */

#ifndef PAIR_ISLAND_RECORDER_H
#define PAIR_ISLAND_RECORDER_H

#include "havok_referenced_objects.h"
#include "havok_pair_recorder.h"

enum
{
	k_inline_island_count = 4,
	k_pair_listener_tag = 0x1c,
	k_island_array_tag = 0x12
};

#define k_recorded_island_external_storage 0x80000000
#define k_recorded_island_capacity_mask 0x7fffffff
#define k_recorded_island_initial_capacity_and_flags 0x80000004

/* The handler's interface. It has no data of its own. */
class c_havok_broadphase_pair_listener
{
public:
	virtual ~c_havok_broadphase_pair_listener() {}

	/* Always gives back the size of the interface alone, whatever the size of the object is. */
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_broadphase_pair_listener),
			k_pair_listener_tag);
	}
	virtual void slot_1(void const *pair_input) = 0;
	virtual void slot_2(void const *pair_input) = 0;
};

struct s_havok_island_pending_additions;

/* Each affected island appears once. The top bit of capacity_and_flags marks borrowed storage.
   The remaining bits give the number of pointers the array can hold. */
struct s_havok_recorded_island_array
{
	s_havok_island_pending_additions **data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_recorded_island_array()
	{
		if ((capacity_and_flags & k_recorded_island_external_storage) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_recorded_island_capacity_mask) *
					sizeof(s_havok_island_pending_additions *), k_island_array_tag);
		}
	}
};

/* The recorder tracks the body being added or removed. It stores the first four island pointers
   here and allocates a larger array if needed. */
class __declspec(novtable) c_havok_island_recorder_storage : public c_havok_broadphase_pair_listener
{
public:
	void *body; /* The fixed body's collidable, which can be either end of a pair. */
	s_havok_recorded_island_array values; /* Islands in order of first encounter, for additions or removals. */
	s_havok_island_pending_additions *storage[k_inline_island_count];

	virtual ~c_havok_island_recorder_storage();
	c_havok_island_recorder_storage() {}
};

/* The dispatcher uses this listener while changing the overlaps of one fixed body. */
class c_havok_pair_island_recorder : public c_havok_island_recorder_storage
{
public:
	c_havok_pair_island_recorder(void *tracked_body)
	{
		values.data = storage;
		values.size = 0;
		values.capacity_and_flags = k_recorded_island_initial_capacity_and_flags;
		body = tracked_body;
	}
	/* pair_input points to an s_havok_broadphase_collision_pair. slot_1 queues an addition
	   and slot_2 a removal on the other body's island. Both skip fixed partners. */
	virtual void slot_1(void const *pair_input);
	virtual void slot_2(void const *pair_input);
};

#endif
