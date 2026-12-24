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

class pair_object_filter
{
public:
	virtual hkBool havok_mask_filter_test_bodies(void const *, void const *) = 0;
};
class pair_collection_filter
{
public:
	virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long, c_havok_filtered_collection const *, long) = 0;
	virtual ~pair_collection_filter() {}
};
class pair_ray_collection_filter
{
public:
	virtual hkBool havok_filter_test_ray_child(void const *, void const *, long) = 0;
	virtual ~pair_ray_collection_filter() {}
};
class pair_ray_filter
{
public:
	virtual hkBool havok_mask_filter_test_ray(void const *, void const *) = 0;
};

class c_contact_rule_fallback : public c_havok_shape_collection_base
{
public:
	c_contact_rule_fallback() { reference_count = 1; }
	hkBool accepts(long a, long b);
};

// The intermediate collision-filter owns the interface subobjects. Its
// destructor unwinds them before the reference-counted c_a subobject.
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
		g_havok_memory_allocator->allocate((long)block, ((pair_filter_base *)block)->flags, 0x22);
	}
};

class c_havok_collision_group_filter : public pair_filter_base
{
public:
	long field_18;
	unsigned long enabled[32];
	c_havok_collision_group_filter();
	c_havok_collision_group_filter(s_havok_mask_filter_description const &settings);
	static void *operator new(unsigned int size)
	{
		c_havok_collision_group_filter *object = (c_havok_collision_group_filter *)havok_allocator()->allocate_4(size, 0x22);
		object->flags = (unsigned short)size;
		return object;
	}
	void havok_mask_filter_enable_groups(long arg_0, long arg_1);
	void havok_mask_filter_disable_pair(long arg_0, long arg_1);
	virtual void *v3() { return &g_havok_mask_filter_type; }
	virtual hkBool havok_mask_filter_test_bodies(void const *, void const *);
	virtual hkBool havok_filter_test_ray_child(void const *, void const *, long);
	virtual hkBool havok_mask_filter_test_ray(void const *, void const *);
	virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long, c_havok_filtered_collection const *, long);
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
