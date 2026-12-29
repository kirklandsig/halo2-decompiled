// @flags /O2 /GL- /GX
// The collision group filter decides which bodies, shape children and rays may meet.
// Each of them has a 32-bit filter key, and every test compares two keys by the same rules.
// Matching nonzero upper 16 bits exclude a pair. Otherwise the low five bits of the first key
// select one of the 32 masks, and the low five bits of the second select the bit that allows the pair.
// A shape key is not a filter key. It identifies a child within a collection.
// The child has its own filter key for these tests.
#include "layout_checks.h"
#include "physlib_agent_table.h"
#include "physlib_shape_collection.h"
#include "physlib_bounded_ray.h"
#include "physlib_shape_owner.h"

#include "pair_filter_class.h"

class c_physlib_filtered_collection
{
public:
	// Only shape_kind and the child filter lookup are called through this view of c_physlib_shape_collection.
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	// Returns the shape kind used to index the dispatcher's type masks. This is slot 5.
	virtual long shape_kind() const { return 0; }
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hit_slot() {}
	virtual void child_count_slot() {}
	virtual void first_key_slot() {}
	virtual void next_key_slot() {}
	virtual void make_shape_slot() {}
	// Returns the child's collision filter key for the supplied shape key. This is slot 14.
	virtual long get_child_collision_filter(long child_shape_key) const { return 0; }
};

// A part of NONE denotes the whole shape. Only the outermost link holds a collision filter.
struct s_physlib_filtered_shape_chain
{
	c_physlib_filtered_collection const *object;
	long part;
	long placement; // Address of the body's placement.
	s_physlib_filtered_shape_chain const *parent;
	char sweep_box_index_id_and_type[0xc];
	long collision_filter;
};

// Returns the filter key of one part of a shape. The first collection above the part supplies it for the
// part's own shape key, whatever links lie between them. Without a collection the key is zero.
// The part must have a parent. The query starts with a pointer to the dispatcher, which groups shapes by type.
// Bit 2 of a type mask means the shape can act as a collection.
__forceinline long physlib_mask_filter_part_key(s_physlib_collision_dispatcher const *const *dispatcher_address,
	s_physlib_filtered_shape_chain const *chain)
{
	s_physlib_filtered_shape_chain const *link = chain->parent;
	do
	{
		if ((bool)(((*dispatcher_address)->type_mask[link->object->shape_kind()] >> _physlib_shape_type_collection) & 1))
		{
			c_physlib_filtered_collection const *const object = link->object;
			long const part = chain->part;
			return object->get_child_collision_filter(part);
		}
		link = link->parent;
	}
	while (link);
	return 0;
}

// @retail 0x2dfbc0 deleting c_physlib_collision_group_filter
// @retail 0x2dfba0 adjustor c_physlib_collision_group_filter 0xc
// @retail 0x2dfbb0 adjustor c_physlib_collision_group_filter 0x10

// The virtual interfaces pass untyped pointers. Each input keeps its filter key in a different place.
CHECK_OFFSET(s_physlib_collection_ray_input, collision_filter, 0x20);
CHECK_OFFSET(s_bounded_ray, collision_filter, 0x24);
CHECK_OFFSET(s_physlib_world_collidable, info.collision_filter, 0x1c);

// Four interface pointers precede leading_word. The 32 masks end at offset 0x9c.
// These checks cover storage layout only.
CHECK_SIZE(s_physlib_mask_filter_settings, 0x84);
CHECK_SIZE(c_physlib_collision_group_filter, 0x9c);
CHECK_OFFSET(c_physlib_collision_group_filter, leading_word, 0x18);
CHECK_OFFSET(c_physlib_collision_group_filter, enabled, 0x1c);
CHECK_SIZE(c_physlib_group_filter_reference_base, 8);
CHECK_OFFSET(c_physlib_group_filter_reference_base, size_and_flags, 4);
CHECK_OFFSET(c_physlib_group_filter_reference_base, reference_count, 6);

// Returns whether the two filter keys permit contact. c_contact_rule_filter in physlib_world.cpp
// falls back on this test when its material test does not exclude the pair.
// This class is the base of the group filter that holds the masks.
// @retail 0x2df8a0
c_physlib_boolean c_physlib_group_filter_reference_base::accepts(long first_key, long second_key)
{
	return static_cast<c_physlib_collision_group_filter &>(*this).test(first_key, second_key);
}

// Return true if the filter allows the ray to hit the selected child.
// Compare the collision filter key in the collection ray input with the child's collision filter key.
// @retail 0x2df8f0
c_physlib_boolean c_physlib_collision_group_filter::physlib_filter_test_ray_child(void const *ray, void const *collection, long child_shape_key)
{
	long child_filter_key = ((c_physlib_filtered_collection const *)collection)->get_child_collision_filter(child_shape_key);
	return test(((s_physlib_collection_ray_input const *)ray)->collision_filter, child_filter_key);
}

// Returns whether the filter keys on the two world collidables allow a collision.
// @retail 0x2df9d0
c_physlib_boolean c_physlib_collision_group_filter::physlib_mask_filter_test_bodies(void const *body_a,
	void const *body_b)
{
	return test(((s_physlib_world_collidable const *)body_a)->info.collision_filter,
		((s_physlib_world_collidable const *)body_b)->info.collision_filter);
}

// Returns true if a shape or one of its parts can collide with the selected child of another collection.
// A whole shape uses the root's filter key. For a part, the first ancestor collection looks up
// the part's filter key from its shape key. Without such a collection, the filter key is zero.
// @retail 0x2dfa20
c_physlib_boolean c_physlib_collision_group_filter::physlib_mask_filter_test_child(s_physlib_collision_dispatcher const *const *dispatcher_address,
	s_physlib_filtered_shape_chain const *chain, long other_body, c_physlib_filtered_collection const *other, long child_shape_key)
{
	long const other_key = other->get_child_collision_filter(child_shape_key);
	long filter_key;
	if (chain->part == NONE)
	{
		s_physlib_filtered_shape_chain const *root = chain;
		while (root->parent)
		{
			root = root->parent;
		}
		filter_key = root->collision_filter;
	}
	else
	{
		filter_key = physlib_mask_filter_part_key(dispatcher_address, chain);
	}
	return test(filter_key, other_key);
}

// Return true if the filter allows the ray to hit the body.
// Compare the collision filter key in the world ray input with the body's collision filter key.
// @retail 0x2dfae0
c_physlib_boolean c_physlib_collision_group_filter::physlib_mask_filter_test_ray(void const *ray, void const *body)
{
	return test(((s_bounded_ray const *)ray)->collision_filter,
		((s_physlib_world_collidable const *)body)->info.collision_filter);
}

// Copies the saved group masks and the word that precedes them into a new filter.
// @retail 0x2dfb30
c_physlib_collision_group_filter::c_physlib_collision_group_filter(s_physlib_mask_filter_settings const &settings)
{
	for (long i = 0; i < k_collision_group_count; i++)
	{
		enabled[i] = settings.enabled[i];
	}
	leading_word = settings.leading_word;
}

// Construct a collision filter with all group pairs enabled.
// Matching nonzero upper halves of the two keys still exclude a pair.
// @retail 0x2dfbf0
c_physlib_collision_group_filter::c_physlib_collision_group_filter()
{
	for (long i = 0; i < k_collision_group_count; i++)
	{
		enabled[i] = k_all_collision_groups_mask;
	}
	leading_word = 0;
}
