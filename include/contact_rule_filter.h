/* The collision filter of the physics world, which decides whether two bodies may touch. It adds one rule to the
   group filter (pair_filter_class.h): a material can keep a convex shape out of contact with the level's fixed body. */

#ifndef CONTACT_RULE_FILTER_H
#define CONTACT_RULE_FILTER_H

#include "pair_filter_class.h"
#include "havok_reference.h"

/* The world keeps this filter. It shares its type descriptor with the group filter. */
class c_havok_bsp_collision_filter : public c_havok_collision_group_filter
{
public:
	virtual void *get_type_descriptor();

	/* Returns true if the first body may collide with the selected shape of the second body.
	   key selects a child of container, or NONE for the second body's own shape.
	   If the first body's root is the fixed body for the level's collision geometry (BSP),
	   a convex shape of the second body may not touch it if its material has k_havok_material_excludes_bsp_flag
	   (contact_shape.h). Otherwise the two root filter keys decide. query is unused. */
	virtual hkBool havok_mask_filter_test_child(
		s_havok_collision_dispatcher const *const *query, s_havok_filtered_shape_chain const *first_body,
		long second_body_address, c_havok_filtered_collection const *container, long key);

	static void *operator new(size_t size);

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_reference_counted *)block)->allocation_size, k_havok_collision_allocation_tag);
	}
};

#endif
