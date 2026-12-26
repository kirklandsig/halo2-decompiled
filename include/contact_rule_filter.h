/* The physics world's collision group filter also checks the material of a child shape against the level. */

#ifndef CONTACT_RULE_FILTER_H
#define CONTACT_RULE_FILTER_H

#include "pair_filter_class.h"
#include "havok_reference.h"

/* The world keeps this filter. It shares its type descriptor with the group filter. */
class c_havok_bsp_collision_filter : public c_havok_collision_group_filter
{
public:
	virtual void *get_type_descriptor();

	/* A convex child's material can forbid contact with the fixed level body. Otherwise the
	   root bodies' collision groups decide. NONE selects the second body's own shape. */
	virtual hkBool havok_mask_filter_test_child(
		s_havok_shape_kind_flags const *const *query, s_havok_filtered_shape_chain const *first_body,
		long second_body_address, c_havok_filtered_collection const *container, long key);

	static void *operator new(size_t size);

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_reference_counted *)block)->allocation_size, k_havok_collision_allocation_tag);
	}
};

#endif
