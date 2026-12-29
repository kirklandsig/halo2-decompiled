/* This table selects the listener for each ordered pair of collidable kinds.
   A collidable represents a physics body or a query volume in collision detection.
   A rigid body has kind 1 (_physlib_collidable_kind_rigid_body) and a query volume has kind 2
   (k_physlib_broadphase_volume_kind).
   The broad phase reports when the objects' bounding boxes start or stop overlapping.
   All 64 slots initially point to the same listener, which ignores both events. */

#ifndef PHYSLIB_PAIR_DISPATCH_H
#define PHYSLIB_PAIR_DISPATCH_H

#include "pair_island_recorder.h"
#include "layout_checks.h"

enum
{
	k_physlib_broadphase_kind_bits = 3,
	k_physlib_broadphase_kind_count = 1 << k_physlib_broadphase_kind_bits,
	k_physlib_broadphase_kind_mask = k_physlib_broadphase_kind_count - 1
};

/* Release the table block to the allocator if construction fails. */
void __cdecl physlib_pair_dispatch_table_free(void *block);

/* The default listener ignores both the start and the end of an overlap. */
struct s_physlib_null_pair_listener : c_physlib_broadphase_pair_listener
{
	virtual void pair_added(void const *) {}
	virtual void pair_removed(void const *) {}
};

/* The world sets the listeners. The first collidable's kind selects the row and the second's selects the column.
   c_physlib_overlap_dispatcher in physlib_overlap_dispatcher.h is a view of this table. Its function
   physlib_broadphase_dispatch_pair_changes looks up and calls the listener for each overlap it reports. */
class c_physlib_pair_dispatch_table
{
public:
	/* The listener for each first and second kind, a c_physlib_broadphase_pair_listener. */
	void *slots[k_physlib_broadphase_kind_count][k_physlib_broadphase_kind_count];
	s_physlib_null_pair_listener default_listener; /* Every slot points here until the world sets another. */

	/* The number that marks the table's block for the physics allocator. */
	enum { block_category = 0x22 };
	static void *operator new(unsigned int size)
	{
		return g_physlib_block_allocator->allocate_block(size, block_category);
	}
	static void __cdecl operator delete(void *block)
	{
		g_physlib_block_allocator->release_block(block, sizeof(c_physlib_pair_dispatch_table), block_category);
	}

	c_physlib_pair_dispatch_table();
	~c_physlib_pair_dispatch_table();

	/* Set the listener for an ordered pair of collidable kinds.
	   The index ranges from 0 to 63. Bits 3 to 5 hold the first kind and bits 0 to 2 hold the second. */
	void physlib_broadphase_set_pair_listener(int index, void *listener)
	{
		slots[index >> k_physlib_broadphase_kind_bits][index & k_physlib_broadphase_kind_mask] = listener;
	}
};

CHECK_SIZE(c_physlib_pair_dispatch_table, 0x104);

#endif
