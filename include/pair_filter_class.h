/* The collision filter that Havok, the physics library, asks which bodies, parts of shapes and rays may meet.
   The same group rules serve all of them. Each has a 32-bit filter key. Its low five bits select one of 32 groups,
   and a table in the filter says which groups collide. Two keys with the same nonzero upper half never meet.
   Start with c_havok_collision_group_filter. */

#ifndef PAIR_FILTER_CLASS_H
#define PAIR_FILTER_CLASS_H

#include "collision_instance_markers.h"
#include "havok_object_base.h"
#include "havok_components.h"
#include "physics_allocator.h"
#include "havok_mask_filter_callbacks.h"

enum
{
	k_havok_group_index_mask = 31,
	k_havok_group_filter_tag = 0x22
};

#define k_havok_exclusion_mask 0xffff0000

class c_havok_filtered_collection;
struct s_havok_collision_dispatcher;
struct s_havok_filtered_shape_chain;
struct s_havok_mask_filter_descriptor;

extern s_havok_mask_filter_descriptor g_havok_mask_filter_type;

/* Decides whether two bodies may meet. */
class pair_object_filter
{
public:
	virtual hkBool havok_mask_filter_test_bodies(void const *body_a, void const *body_b) = 0;
};

/* Decides whether a shape may meet one child of a shape collection. */
class pair_collection_filter
{
public:
	virtual hkBool havok_mask_filter_test_child(s_havok_collision_dispatcher const *const *dispatcher_address,
		s_havok_filtered_shape_chain const *chain, long other_body,
		c_havok_filtered_collection const *other, long child_shape_key) = 0;
	virtual ~pair_collection_filter() {}
};

/* Decides whether a ray may hit one child of a shape collection. */
class pair_ray_collection_filter
{
public:
	virtual hkBool havok_filter_test_ray_child(void const *ray, void const *collection, long child_shape_key) = 0;
	virtual ~pair_ray_collection_filter() {}
};

/* Decides whether a ray may hit a body. */
class pair_ray_filter
{
public:
	virtual hkBool havok_mask_filter_test_ray(void const *ray, void const *body) = 0;
};

/* The reference-counted start of the group filter, as c_havok_filter_reference_base is of the default filter.
   accepts() returns true if the two filter keys allow a collision. It treats this object as the
   c_havok_collision_group_filter it belongs to and calls that filter's test. */
class c_havok_group_filter_reference_base : public c_havok_shape_collection_base
{
public:
	c_havok_group_filter_reference_base() { reference_count = 1; }
	hkBool accepts(long first_key, long second_key);
};

/* The filter exposes four interfaces. After destruction, operator delete uses the saved
   size_and_flags to return the block to the allocator. */
class pair_filter_base : public c_havok_group_filter_reference_base,
	public pair_object_filter, public pair_collection_filter,
	public pair_ray_collection_filter, public pair_ray_filter
{
public:
	virtual hkBool havok_mask_filter_test_bodies(void const *body_a, void const *body_b) = 0;
	virtual hkBool havok_mask_filter_test_child(s_havok_collision_dispatcher const *const *dispatcher_address,
		s_havok_filtered_shape_chain const *chain, long other_body,
		c_havok_filtered_collection const *other, long child_shape_key) = 0;
	virtual hkBool havok_filter_test_ray_child(void const *ray, void const *collection, long child_shape_key) = 0;
	virtual hkBool havok_mask_filter_test_ray(void const *ray, void const *body) = 0;
	static void __cdecl operator delete(void *block)
	{
		g_havok_memory_allocator->release_block(
			(long)block, ((pair_filter_base *)block)->size_and_flags, k_havok_group_filter_tag);
	}
};

/* The low five bits of each key select one of 32 groups. Each word in enabled has a bit set
   for every group that group can collide with. The callbacks use c_havok_mask_filter_view
   to copy the masks without the four interfaces. */
class c_havok_collision_group_filter : public pair_filter_base
{
public:
	long leading_word; /* Saved and restored with the masks, zero for a new filter. Nothing tests it. */
	unsigned long enabled[k_collision_group_count];

	/* Start with all pairs enabled, or copy the masks from the description. */
	c_havok_collision_group_filter();
	c_havok_collision_group_filter(s_havok_mask_filter_settings const &settings);
	static void *operator new(unsigned int size)
	{
		c_havok_collision_group_filter *object =
			(c_havok_collision_group_filter *)havok_allocator()->allocate_block(
				size, k_havok_group_filter_tag);
		object->size_and_flags = (unsigned short)size;
		return object;
	}
	/* Enables every pair across the two group masks in both directions. */
	void havok_mask_filter_enable_groups(long group_mask, long other_group_mask);
	/* Disable both directions for two group indices in the range 0 to 31. */
	void havok_mask_filter_disable_pair(long group, long other_group);
	virtual void *get_type_descriptor() { return &g_havok_mask_filter_type; }
	virtual hkBool havok_mask_filter_test_bodies(void const *body_a, void const *body_b);
	virtual hkBool havok_filter_test_ray_child(void const *ray, void const *collection, long child_shape_key);
	virtual hkBool havok_mask_filter_test_ray(void const *ray, void const *body);
	/* Returns true if the shape or its part may collide with the child named by child_shape_key in other.
	   Compares the child's filter key with the root key when chain->part is NONE.
	   For a part, asks the first ancestor collection for that part's key, using zero if there
	   is no such collection. This filter ignores other_body. */
	virtual hkBool havok_mask_filter_test_child(s_havok_collision_dispatcher const *const *dispatcher_address,
		s_havok_filtered_shape_chain const *chain, long other_body,
		c_havok_filtered_collection const *other, long child_shape_key);

	/* Returns true if the two filter keys allow a collision. Matching nonzero upper halves
	   rule out a collision. The group table decides all other cases. */
	__forceinline hkBool test(long first_key, long second_key) const
	{
		hkBool result;
		if (((first_key ^ second_key) & k_havok_exclusion_mask) == 0 &&
			(first_key & k_havok_exclusion_mask) != 0)
		{
			result.m_bool = false;
			return result;
		}
		result.m_bool = (enabled[first_key & k_havok_group_index_mask] &
			(1 << (second_key & k_havok_group_index_mask))) != 0;
		return result;
	}
};

#endif
