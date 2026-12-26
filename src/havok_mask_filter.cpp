// @flags /O2 /GL- /GX
// Bodies, shape children and rays use the same collision rules. Matching nonzero upper 16 bits
// exclude a pair. Otherwise the low five bits of the first key select a mask, and the low five
// bits of the second select the bit that allows the pair.
#include "layout_checks.h"

#include "pair_filter_class.h"

#define k_shape_kind_collection_bit 2

class c_havok_filtered_collection
{
public:
	// The numbered entries only hold the places of the shape's other virtual functions.
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	// Slot 5 returns the shape kind used to index the dispatcher's type masks.
	virtual long shape_kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	// Slot 14 returns the child's collision filter key. The argument is its shape key.
	virtual long key(long index) const { return 0; }
};

// A body keeps its filter key at the first of these places. The two kinds of ray query use the others.
struct s_havok_filter_key_view
{
	char unknown0[0x1c];
	long body_key;
	long shape_ray_key;
	long world_ray_key;
};

// A part of NONE denotes the whole shape. Its filter key is at offset 0x1c in the outermost link.
struct s_havok_filtered_shape_chain
{
	c_havok_filtered_collection const *object;
	long part;
	long placement; // Address of the body's placement.
	s_havok_filtered_shape_chain const *parent;
	char unknown10[0xc];
	long collision_filter;
};

// Bit 2 in the dispatcher's type mask means the shape can act as a collection.
struct s_havok_shape_kind_flags
{
	char unknown0[0x10c];
	unsigned long flags[1];
};

// Returns the filter key of one part of a shape. The first collection above the part supplies it for the
// part's own index, whatever links lie between them. Without a collection the key is zero.
// The part must have a parent.
__forceinline long havok_mask_filter_part_key(s_havok_shape_kind_flags const *const *kinds, s_havok_filtered_shape_chain const *chain)
{
	s_havok_filtered_shape_chain const *link = chain->parent;
	do
	{
		if ((bool)(((*kinds)->flags[link->object->shape_kind()] >> k_shape_kind_collection_bit) & 1))
		{
			c_havok_filtered_collection const *const object = link->object;
			long const part = chain->part;
			return object->key(part);
		}
		link = link->parent;
	}
	while (link);
	return 0;
}

// @retail 0x2dfbc0 deleting c_havok_collision_group_filter
// @retail 0x2dfba0 adjustor c_havok_collision_group_filter 0xc
// @retail 0x2dfbb0 adjustor c_havok_collision_group_filter 0x10

// Four interface pointers precede leading_word. The 32 masks end at offset 0x9c.
// These checks cover storage layout only.
CHECK_SIZE(s_havok_mask_filter_settings, 0x84);
CHECK_SIZE(c_havok_collision_group_filter, 0x9c);
CHECK_OFFSET(c_havok_collision_group_filter, leading_word, 0x18);
CHECK_OFFSET(c_havok_collision_group_filter, enabled, 0x1c);
CHECK_SIZE(c_contact_rule_fallback, 8);
CHECK_OFFSET(c_contact_rule_fallback, size_and_flags, 4);
CHECK_OFFSET(c_contact_rule_fallback, reference_count, 6);

// @retail 0x2df8a0
hkBool c_contact_rule_fallback::accepts(long first_key, long second_key)
{
	return static_cast<c_havok_collision_group_filter &>(*this).test(first_key, second_key);
}

// Return true if the filter allows the ray to hit the selected child.
// Compare the ray's shape query key with the child's collision filter key.
// @retail 0x2df8f0
hkBool c_havok_collision_group_filter::havok_filter_test_ray_child(void const *ray, void const *collection, long child_index)
{
	long child_key = ((c_havok_filtered_collection const *)collection)->key(child_index);
	return test(((s_havok_filter_key_view const *)ray)->shape_ray_key, child_key);
}

// @retail 0x2df9d0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_bodies(void const *body_a, void const *body_b)
{
	return test(((s_havok_filter_key_view const *)body_a)->body_key,
		((s_havok_filter_key_view const *)body_b)->body_key);
}

// Tests whether a shape or one of its parts can collide with the selected child of another collection.
// Whole shapes use the root filter. Parts use the first ancestor collection's key, or zero if there is none.
// @retail 0x2dfa20
hkBool c_havok_collision_group_filter::havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *kinds, s_havok_filtered_shape_chain const *chain, long other_body, c_havok_filtered_collection const *other, long index)
{
	long const other_key = other->key(index);
	long filter_key;
	if (chain->part == NONE)
	{
		s_havok_filtered_shape_chain const *root = chain;
		while (root->parent)
		{
			root = root->parent;
		}
		filter_key = root->collision_filter;
	}
	else
	{
		filter_key = havok_mask_filter_part_key(kinds, chain);
	}
	return test(filter_key, other_key);
}

// Return true if the filter allows the ray to hit the body.
// Compare the ray's world query key with the body's collision filter key.
// @retail 0x2dfae0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_ray(void const *ray, void const *body)
{
	return test(((s_havok_filter_key_view const *)ray)->world_ray_key,
		((s_havok_filter_key_view const *)body)->body_key);
}

// @retail 0x2dfb30
c_havok_collision_group_filter::c_havok_collision_group_filter(s_havok_mask_filter_settings const &settings)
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
c_havok_collision_group_filter::c_havok_collision_group_filter()
{
	for (long i = 0; i < k_collision_group_count; i++)
	{
		enabled[i] = k_all_collision_groups_mask;
	}
	leading_word = 0;
}
