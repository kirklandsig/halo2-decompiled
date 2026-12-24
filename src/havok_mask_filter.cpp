// @flags /O2 /GL- /GX
// Havok (third-party physics library): a filter over pairs of 32-bit keys.
// Two keys whose top 16 bits are equal and nonzero never pair; otherwise the
// pair is enabled by bit (second & 31) of word (first & 31) of a 32-word
// table. The filter answers through four interfaces: for two keys, and for
// two objects whose keys it reads.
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
	// the object's kind, an index into a per-kind flags table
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

// a pair's side seen as a chain: an object, the key of the part concerned
// (-1 for the whole), and the chain it belongs to; the outermost link carries
// the key at +0x1c
struct s_havok_filtered_shape_chain
{
	c_havok_filtered_collection const *object;
	long part;
	long field_8;
	s_havok_filtered_shape_chain const *parent;
	char unknown10[0xc];
	long collision_filter;
};

// per-kind flags, bit 2: an object of that kind gives the key of its parts
struct s_havok_shape_kind_flags
{
	char unknown0[0x10c];
	unsigned long flags[1];
};

// the key of a chain's part: from the first link up whose kind gives keys
// for its parts, else 0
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

// Retail 0x2dfbf0 installs four interface vptrs before field_18; its
// 32-word table ends at +0x9c. These assert storage only, not vtable identity.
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

// Tells whether a ray may hit one child of a shape collection, by their filter keys.
// @retail 0x2df8f0
hkBool c_havok_collision_group_filter::havok_filter_test_ray_child(void const *arg_0, void const *arg_1, long arg_2)
{
	long b = ((c_havok_filtered_collection const *)arg_1)->key(arg_2);
	return test(((s_havok_filter_key_view const *)arg_0)->shape_ray_key, b);
}

// Tells whether two bodies may collide, by their filter keys.
// @retail 0x2df9d0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_bodies(void const *arg_0, void const *arg_1)
{
	return test(((s_havok_filter_key_view const *)arg_0)->body_key,
		((s_havok_filter_key_view const *)arg_1)->body_key);
}

// the key of a chain (its outermost link's for the whole, else its part's)
// against another object's key for one of its parts
// @retail 0x2dfa20
hkBool c_havok_collision_group_filter::havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *kinds, s_havok_filtered_shape_chain const *chain, long arg_2, c_havok_filtered_collection const *other, long index)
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

// Tells whether a ray may hit a body, by their filter keys.
// @retail 0x2dfae0
hkBool c_havok_collision_group_filter::havok_mask_filter_test_ray(void const *arg_0, void const *arg_1)
{
	return test(((s_havok_filter_key_view const *)arg_0)->world_ray_key,
		((s_havok_filter_key_view const *)arg_1)->body_key);
}

// Filters object pairs, shape children and rays using group exclusions and a table of enabled pairs.
// @retail 0x2dfb30
c_havok_collision_group_filter::c_havok_collision_group_filter(s_havok_mask_filter_description const &settings)
{
	for (long i = 0; i < 32; i++)
	{
		enabled[i] = settings.enabled[i];
	}
	field_18 = settings.field_0;
}

// every pair enabled
// @retail 0x2dfbf0
c_havok_collision_group_filter::c_havok_collision_group_filter()
{
	for (long i = 0; i < 32; i++)
	{
		enabled[i] = 0xffffffff;
	}
	field_18 = 0;
}
