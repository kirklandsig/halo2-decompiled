// Havok (third-party physics library): the collision filter that decides by groups which bodies, shape
// parts and rays may meet. The four interfaces share the key comparison below.

#ifndef PAIR_FILTER_CLASS_H
#define PAIR_FILTER_CLASS_H
#include "collision_instance_markers.h"
#include "havok_bsp_surface_keys.h"
#include "havok_components.h"
#include "physics_allocator.h"

class c_havok_filtered_collection;
struct s_havok_shape_kind_flags;
struct s_havok_filtered_shape_chain;
struct s_havok_mask_filter_description;
struct s_havok_mask_filter_descriptor;
extern s_havok_mask_filter_descriptor g_havok_mask_filter_type;

// Decides whether two bodies may meet.
class pair_object_filter
{
public:
	virtual hkBool havok_mask_filter_test_bodies(void const *, void const *) = 0;
};

// Decides whether a shape may meet one child of a shape collection.
class pair_collection_filter
{
public:
	virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long, c_havok_filtered_collection const *, long) = 0;
	virtual ~pair_collection_filter() {}
};

// Decides whether a ray may hit one child of a shape collection.
class pair_ray_collection_filter
{
public:
	virtual hkBool havok_filter_test_ray_child(void const *, void const *, long) = 0;
	virtual ~pair_ray_collection_filter() {}
};

// Decides whether a ray may hit a body.
class pair_ray_filter
{
public:
	virtual hkBool havok_mask_filter_test_ray(void const *, void const *) = 0;
};

// The reference-counted start of the filter. accepts() treats the object as the
// c_havok_collision_group_filter it belongs to and runs its test on two keys.
class c_contact_rule_fallback : public c_havok_shape_collection_base
{
public:
	c_contact_rule_fallback() { reference_count = 1; }
	hkBool accepts(long a, long b);
};

// The filter without its rules: the counted object with the four interfaces, which its destructor takes
// down first. operator delete gives the block back to the allocator; size_and_flags holds the block's size.
class pair_filter_base : public c_contact_rule_fallback,
	public pair_object_filter, public pair_collection_filter,
	public pair_ray_collection_filter, public pair_ray_filter
{
public:
	virtual hkBool havok_mask_filter_test_bodies(void const *, void const *) = 0;
	virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long, c_havok_filtered_collection const *, long) = 0;
	virtual hkBool havok_filter_test_ray_child(void const *, void const *, long) = 0;
	virtual hkBool havok_mask_filter_test_ray(void const *, void const *) = 0;
	static void __cdecl operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((pair_filter_base *)block)->size_and_flags, 0x22);
	}
};

// The filter over 32 groups. The low 5 bits of a key are its group; enabled has one word for each group,
// with a bit for every group it may meet.
class c_havok_collision_group_filter : public pair_filter_base
{
public:
	long field_18;
	unsigned long enabled[32];
	c_havok_collision_group_filter();
	c_havok_collision_group_filter(s_havok_mask_filter_description const &settings);
	static void *operator new(unsigned int size)
	{
		c_havok_collision_group_filter *object = (c_havok_collision_group_filter *)havok_allocator()->allocate_block(size, 0x22);
		object->size_and_flags = (unsigned short)size;
		return object;
	}
	// Enables every pair across the two group masks in both directions.
	void havok_mask_filter_enable_groups(long group_mask, long other_group_mask);
	void havok_mask_filter_disable_pair(long group, long other_group);
	virtual void *get_type_descriptor() { return &g_havok_mask_filter_type; }
	virtual hkBool havok_mask_filter_test_bodies(void const *, void const *);
	virtual hkBool havok_filter_test_ray_child(void const *, void const *, long);
	virtual hkBool havok_mask_filter_test_ray(void const *, void const *);
	virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long, c_havok_filtered_collection const *, long);
	// Matching nonzero upper halves rule out a collision. The table decides all other cases.
	__forceinline hkBool test(long a, long b) const
	{
		hkBool result;
		if (((a ^ b) & 0xffff0000) == 0 && (a & 0xffff0000) != 0)
		{
			result.m_bool = false;
			return result;
		}
		result.m_bool = (enabled[a & 31] & (1 << (b & 31))) != 0;
		return result;
	}
};
#endif
