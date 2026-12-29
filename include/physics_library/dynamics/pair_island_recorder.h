/* Records which simulation islands need updates when a fixed body enters or leaves the world. An island groups bodies
   that the physics solver processes together. The physics library skips other fixed bodies and queues each overlap
   change on the other body's island. The recorder lists each affected island once. */

#ifndef PAIR_ISLAND_RECORDER_H
#define PAIR_ISLAND_RECORDER_H

#include "physlib_referenced_objects.h"
#include "physlib_pair_recorder.h"
#include "layout_checks.h"
#include "physlib_stack_arrays.h"

enum
{
	k_inline_island_count = 4,
	k_pair_listener_tag = 0x1c
};

#define k_recorded_island_initial_capacity_and_flags 0x80000004
CHECK_LAYOUT(k_recorded_island_initial_capacity_and_flags == (k_physlib_array_unowned_flag | k_inline_island_count));

/* The broad phase dispatcher reports overlaps of bounding boxes through this interface. It skips pairs in both
   lists. It calls pair_added for new overlaps that pass the filter and pair_removed for ended overlaps.
   The interface has no data of its own. */
class c_physlib_broadphase_pair_listener
{
public:
	virtual ~c_physlib_broadphase_pair_listener() {}

	/* Returns the block to the physics allocator. It always supplies the size of the
	   interface alone, whatever the size of the object is. */
	static void operator delete(void *block)
	{
		g_physlib_block_allocator->release_block(block, sizeof(c_physlib_broadphase_pair_listener),
			k_pair_listener_tag);
	}
	virtual void pair_added(void const *pair_input) = 0;
	virtual void pair_removed(void const *pair_input) = 0;
};

/* The recorder's list of affected islands. Its destructor frees the array unless the top bit of
   capacity_and_flags marks borrowed storage. The callbacks add islands through
   s_physlib_affected_island_list, another view of the same list. */
struct s_physlib_recorded_island_array
{
	s_physlib_island_pair_queue **data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_recorded_island_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_island_pair_queue *), k_physlib_array_block_tag);
		}
	}
};

/* The recorder tracks the body being added or removed. It stores the first four island pointers
   here and allocates a larger array if needed. */
class __declspec(novtable) c_physlib_island_recorder_storage : public c_physlib_broadphase_pair_listener
{
public:
	void *body;	/* The part of the fixed body that holds its collision shape and pair link.
	   It can be either end of a pair. */
	s_physlib_recorded_island_array islands; /* Islands in order of first encounter, for additions or removals. */
	s_physlib_island_pair_queue *storage[k_inline_island_count];

	virtual ~c_physlib_island_recorder_storage();
	c_physlib_island_recorder_storage() {}
};

/* The dispatcher uses this listener while changing the overlaps of one fixed body. */
class c_physlib_pair_island_recorder : public c_physlib_island_recorder_storage
{
public:
	c_physlib_pair_island_recorder(void *tracked_body)
	{
		islands.data = storage;
		islands.size = 0;
		islands.capacity_and_flags = k_recorded_island_initial_capacity_and_flags;
		body = tracked_body;
	}
	/* pair_added queues a new overlap on the other body's island, and pair_removed one that ends.
	   Both skip fixed partners. pair_input points to an s_physlib_broadphase_collision_pair. */
	virtual void pair_added(void const *pair_input);
	virtual void pair_removed(void const *pair_input);
};

/* This view of c_physlib_island_pair_collector in physlib_island_broad_phase.cpp has only the update of the island's
   pairs to match the original's code. */
#define c_physlib_island_pair_update_view c_physlib_island_pair_collector
class c_physlib_island_pair_update_view
{
public:
	void physlib_island_update_pairs(s_physlib_overlap_pair *added, long added_count,
		s_physlib_overlap_pair *removed, long removed_count);
};
#undef c_physlib_island_pair_update_view

#endif
