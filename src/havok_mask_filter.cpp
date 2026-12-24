// @flags /O2 /GL- /GX
// Bodies, shape children and rays use the same collision rules. Matching nonzero upper 16 bits
// exclude a pair. Otherwise the low five bits of the first key select a mask, and the low five
// bits of the second select the bit that allows the pair.
#include <stddef.h>

#include "pair_filter_class.h"

class c_havok_filtered_collection
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	// The shape kind indexes the flags table.
	virtual long slot_5() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual long key(long index) const { return 0; }
};

struct s_havok_filter_key_view
{
	char unknown0[0x1c];
	long body_key;
	long shape_ray_key;
	long world_ray_key;
};

// A part of -1 denotes the whole shape. Its filter key is at offset 0x1c in the outermost link.
struct s_havok_filtered_shape_chain
{
	c_havok_filtered_collection const *object;
	long part;
	long field_8;
	s_havok_filtered_shape_chain const *parent;
	char unknown10[0xc];
	long collision_filter;
};

// Bit 2 marks shape kinds that supply filter keys for their children.
struct s_havok_shape_kind_flags
{
	char unknown0[0x10c];
	unsigned long flags[1];
};

// The first ancestor that supplies keys looks up the original part index. The fallback key is zero.
__forceinline long havok_mask_filter_part_key(s_havok_shape_kind_flags const *const *kinds, s_havok_filtered_shape_chain const *chain)
{
	s_havok_filtered_shape_chain const *link = chain->parent;
	do
	{
		if ((bool)(((*kinds)->flags[link->object->slot_5()] >> 2) & 1))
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

struct s_havok_mask_filter_description
{
	long field_0;
	unsigned long enabled[32];
};
// @retail 0x2dfbc0 deleting c_havok_collision_group_filter
// @retail 0x2dfba0 adjustor c_havok_collision_group_filter 0xc
// @retail 0x2dfbb0 adjustor c_havok_collision_group_filter 0x10

// Four interface pointers precede field_18. The 32 masks end at offset 0x9c.
// These checks cover storage layout only.
typedef char assert_pair_filter_size[(sizeof(c_havok_collision_group_filter) == 0x9c) ? 1 : -1];
typedef char assert_pair_filter_field[(offsetof(c_havok_collision_group_filter, field_18) == 0x18) ? 1 : -1];
typedef char assert_pair_filter_table[(offsetof(c_havok_collision_group_filter, enabled) == 0x1c) ? 1 : -1];
typedef char assert_pair_reference_size[(sizeof(c_contact_rule_fallback) == 8) ? 1 : -1];
typedef char assert_pair_allocation_size[(offsetof(c_contact_rule_fallback, flags) == 4) ? 1 : -1];
typedef char assert_pair_reference_count[(offsetof(c_contact_rule_fallback, reference_count) == 6) ? 1 : -1];

// @retail 0x2df8a0
hkBool c_contact_rule_fallback::accepts(long a, long b)
{
	return static_cast<c_havok_collision_group_filter &>(*this).test(a, b);
}

// A ray inside a collection uses its shape key to test a single child.
// @retail 0x2df8f0
hkBool c_havok_collision_group_filter::havok_filter_test_ray_child(void const *ray, void const *collection, long child_index)
{
	long b = ((c_havok_filtered_collection const *)collection)->key(child_index);
	return test(((s_havok_filter_key_view const *)ray)->shape_ray_key, b);
}

// @retail 0x2df9d0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_bodies(void const *body_a, void const *body_b)
{
	return test(((s_havok_filter_key_view const *)body_a)->body_key,
		((s_havok_filter_key_view const *)body_b)->body_key);
}

// Whole shapes use the root filter. Individual parts use the key supplied by an ancestor.
// @retail 0x2dfa20
hkBool c_havok_collision_group_filter::havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *kinds, s_havok_filtered_shape_chain const *chain, long other_body, c_havok_filtered_collection const *other, long index)
{
	long const b = other->key(index);
	long a;
	if (chain->part == -1)
	{
		s_havok_filtered_shape_chain const *root = chain;
		while (root->parent)
		{
			root = root->parent;
		}
		a = root->collision_filter;
	}
	else
	{
		a = havok_mask_filter_part_key(kinds, chain);
	}
	return test(a, b);
}

// A ray tested against a body uses its world key.
// @retail 0x2dfae0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_ray(void const *ray, void const *body)
{
	return test(((s_havok_filter_key_view const *)ray)->world_ray_key,
		((s_havok_filter_key_view const *)body)->body_key);
}

// @retail 0x2dfb30
c_havok_collision_group_filter::c_havok_collision_group_filter(s_havok_mask_filter_description const &settings)
{
	for (long i = 0; i < 32; i++)
	{
		enabled[i] = settings.enabled[i];
	}
	field_18 = settings.field_0;
}

// All group pairs start enabled. The exclusion for matching upper bits still applies.
// @retail 0x2dfbf0
c_havok_collision_group_filter::c_havok_collision_group_filter()
{
	for (long i = 0; i < 32; i++)
	{
		enabled[i] = 0xffffffff;
	}
	field_18 = 0;
}
