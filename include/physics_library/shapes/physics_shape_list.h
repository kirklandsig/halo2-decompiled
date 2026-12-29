/* The list shape that the game builds at run time: a collision shape made of other shapes, its children. It retains
   each child and pairs it with an optional filter key. Bounds include all children. Ray tests can filter them
   individually. Start at c_physics_shape_list. The records before it are its array of children and the
   description from which a list can be built. */

#ifndef PHYSICS_SHAPE_LIST_H
#define PHYSICS_SHAPE_LIST_H

#include "physlib_growable_array.h"
#include "physlib_shape_type_names.h"
#include "shape_user_value.h"
#include "allocated_shape_queries.h"
#include "shape_child_list.h"
#include "child_transform_sizes.h"
#include "layout_checks.h"

/* Room for the k_shape_list_inline_child_count children in the list itself. The high bit marks memory that the
   array does not free. */
#define k_shape_list_inline_capacity 0x80000004

enum
{
	k_shape_list_inline_child_count = 4
};

/* One child of the list with its collision filter key, the number that a collision filter tests
   (physlib_mask_filter.cpp). The list retains the child shape. The key is zero if none is supplied. */
struct s_physlib_referenced_child
{
	union
	{
		c_physlib_referenced_object *retained_object;
		c_physlib_referenced_object *object;
	};
	long collision_filter;
};

PHYSLIB_GROWABLE_ARRAY(physlib_child_pairs, s_physlib_referenced_child);
PHYSLIB_GROWABLE_ARRAY(physlib_shape_references, c_physlib_referenced_object *);
PHYSLIB_GROWABLE_ARRAY(physlib_filter_keys, long);

/* Describes a shape list so that it can be built or exported. The child shapes and their filter keys
   are in parallel arrays. physlib_shape_list_init_description starts both arrays empty.
   physlib_shape_list_release_description frees the storage they own. s_physlib_shape_list_settings in
   physlib_shape_list_import.h is a view of this record that skips the child shapes. */
struct s_physlib_shape_list_info
{
	union
	{
		long user_value;
		s_physlib_shape_description_header shape_info;
	};
	physlib_shape_references child_shapes;
	physlib_filter_keys child_filters;
};

/* Imports and exports the children of a list with their filter keys. This is a view of c_physics_shape_list, and
   the checks at the end of this file compare the two layouts. Import skips null shapes and gives each child a key
   of zero if the caller passes no array of keys. The constructor that takes a description passes none if the
   array sizes differ. */
class c_physlib_shape_list_storage : public c_physlib_shape_user_value
{
public:
	physlib_child_pairs pairs;

	/* Fills the description from the list: its user value, and one shape and one filter key per child. */
	void physlib_shape_list_export_entries(s_physlib_shape_list_info *description) const;

	/* Builds the list by pairing each nonnull shape with the filter key at the same index.
	   The list retains each nonnull shape. Without an array of keys its key is zero.
	   A null shape still counts but leaves the corresponding entry untouched. */
	void physlib_shape_list_set_children(
		c_physlib_referenced_object **shapes, long child_count, long const *filter_keys);
};

class c_physlib_reference_counted;

/* An array with room for four children in itself. The high bit of capacity_and_flags says that the memory
   is not the array's to free. */
struct s_physlib_inline_child_array : physlib_child_pairs
{
	s_physlib_referenced_child embedded[k_shape_list_inline_child_count];

	s_physlib_inline_child_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_shape_list_inline_capacity;
	}

	~s_physlib_inline_child_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_referenced_child *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_referenced_child),
				k_physlib_array_block_tag);
		}
	}
};

/* The allocated list. It has the same layout as the list that lies in a tag (c_physlib_shape_list) and uses
   that one's queries. */
class c_physics_shape_list : public c_shape_query_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_shape_list_allocation_tag)
	s_physlib_inline_child_array children;

	/* Builds a list of the given shapes without filter keys. */
	c_physics_shape_list(c_physlib_reference_counted **shapes, long count);
	/* Builds the list from the description's user value, child shapes and matching filter keys.
	   Ignores all keys when their count differs from the shape count. */
	c_physics_shape_list(s_physlib_shape_list_info const *lists);
	/* Releases every entry, so each must contain a child by destruction time. */
	virtual ~c_physics_shape_list();

	virtual void *get_type_descriptor()
	{
		return ((c_physlib_shape_list *)this)->c_physlib_shape_list::get_type_descriptor();
	}
	virtual long shape_kind() const { return _physlib_shape_type_list; }
	/* Combines the child bounds, starting with the first child. The list must be nonempty. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
	{
		list().c_physlib_shape_list::get_bounds((__m128 const *)transform, tolerance, out);
	}
	/* Returns the greatest projection of any child along direction. The list must be nonempty
	   because the search starts at child zero. */
	virtual float reach(__m128 const &direction) const
	{
		return list().c_physlib_shape_collection::physlib_collection_get_maximum_projection(&direction);
	}
	/* Tests a ray against every child that the ray's filter accepts, or against all of them without a filter.
	   cast_ray returns a nonzero result for a hit and records the key of the last child that reports one.
	   collect_hit passes the collector to every accepted child.
	   Both queries require a nonempty list because they start at child zero. */
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const
	{
		return list().c_physlib_shape_collection::physlib_collection_cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
	{
		list().c_physlib_shape_collection::physlib_collection_collect_ray_hits(
			(s_physlib_collection_ray_input const *)ray,
			(s_physlib_collection_ray_body const *)body, collector);
	}
	virtual long child_count() { return children.size; }
	/* Returns zero as the first child key, even for an empty list.
	   Keys are child indices. next_key returns NONE after the last child. */
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return list().next((int)index); }
	/* Returns the child at index, which exists already, so storage stays untouched. */
	virtual void const *make_shape(dword index, void *storage) const
	{
		return list().c_physlib_shape_list::make_shape(index, storage);
	}
	/* Returns the collision filter key for the child at index.
	   get_child uses the same index to return the shape. */
	virtual long get_child_collision_filter(long index) const
	{
		return list().c_physlib_shape_list::get_child_collision_filter(index);
	}
	virtual void const *get_child(long index) const
	{
		return list().c_physlib_shape_list::physlib_shape_list_get_child(index);
	}
	virtual void unused_callback(long unused) {} /* does nothing, and nothing in the source calls it */

private:
	c_physlib_shape_list const &list() const { return *(c_physlib_shape_list const *)this; }
};

CHECK_LAYOUT(offsetof(c_physics_shape_list, children) == offsetof(c_physlib_shape_list_storage, pairs));
CHECK_LAYOUT(offsetof(c_physics_shape_list, children.size) == offsetof(c_physlib_shape_list, count));
CHECK_LAYOUT(offsetof(c_physics_shape_list, children.embedded) == offsetof(c_physlib_shape_list, inline_children));
CHECK_SIZE(c_physics_shape_list, k_physics_shape_list_size);

#endif
