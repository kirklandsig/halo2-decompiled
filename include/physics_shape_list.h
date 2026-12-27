/* A collision shape built at run time from a list of children. The list holds a reference
   to each child and can give each one a separate collision filter. The description stores
   shapes and filters separately. The list pairs them for bounds and ray queries. */

#ifndef PHYSICS_SHAPE_LIST_H
#define PHYSICS_SHAPE_LIST_H

#include "havok_growable_array.h"
#include "havok_shape_type_names.h"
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

/* The list retains the child shape. It copies the optional collision filter key without
   taking a reference to it. */
struct s_havok_referenced_child
{
	union
	{
		c_havok_referenced_object *retained_object;
		c_havok_referenced_object *object;
	};
	c_havok_referenced_object *collision_filter;
};

typedef s_havok_referenced_child s_havok_child_filter_pair;

HAVOK_GROWABLE_ARRAY(havok_child_pairs, s_havok_child_filter_pair);
HAVOK_GROWABLE_ARRAY(havok_shape_references, c_havok_referenced_object *);

/* The description stores child shapes and their filters in parallel arrays. The defaults
   and cleanup callbacks handle the array storage. s_havok_shape_list_settings reads filter keys. */
struct s_havok_shape_list_info
{
	union
	{
		long user_value;
		s_havok_shape_description_header shape_info;
	};
	havok_shape_references child_shapes;
	havok_shape_references child_filters;
};

/* The list pairs each shape with its filter when it imports the description. */
class c_havok_shape_list_storage : public c_havok_shape_user_value
{
public:
	havok_child_pairs pairs;

	/* Copies the list's user value and writes one shape and filter per child. */
	void havok_shape_list_export_entries(s_havok_shape_list_info *lists) const;

	/* Builds the list by pairing each nonnull shape with the filter at the same index.
	   The list retains each nonnull shape. A missing filter array gives it a null filter.
	   A null shape still counts but leaves the corresponding entry untouched. */
	void havok_shape_list_set_children(
		c_havok_referenced_object **shapes, long child_count, c_havok_referenced_object **filters);
};

class c_havok_reference_counted;

/* An array with room for four children in itself. The high bit of capacity_and_flags says that the memory
   is not the array's to free. */
struct s_havok_inline_child_array : havok_child_pairs
{
	s_havok_child_filter_pair embedded[k_shape_list_inline_child_count];

	s_havok_inline_child_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_shape_list_inline_capacity;
	}

	~s_havok_inline_child_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			s_havok_referenced_child *block = data;
			g_havok_block_allocator->release_block(block,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_referenced_child),
				k_havok_array_block_tag);
		}
	}
};

/* The allocated list. It has the same layout as the list that lies in a tag (c_havok_shape_list) and uses
   that one's queries. */
class c_physics_shape_list : public c_shape_query_base
{
public:
	HAVOK_REFERENCED_NEW(k_shape_list_allocation_tag)
	s_havok_inline_child_array children;

	c_physics_shape_list(c_havok_reference_counted **shapes, long count);
	/* Builds the list from the description's user value, child shapes and matching filters.
	   Ignores all filters when their count differs from the shape count. */
	c_physics_shape_list(s_havok_shape_list_info const *lists);
	/* Releases every entry, so each must contain a child by destruction time. */
	virtual ~c_physics_shape_list();

	virtual void *get_type_descriptor()
	{
		return ((c_havok_shape_list *)this)->c_havok_shape_list::get_type_descriptor();
	}
	virtual long shape_kind() const { return _havok_shape_type_list; }
	/* Combines the child bounds, starting with the first child. The list must be nonempty. */
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
	{
		list().c_havok_shape_list::get_bounds((__m128 const *)transform, tolerance, out);
	}
	/* Returns the greatest projection of any child along direction. The list must be nonempty
	   because the search starts at child zero. */
	virtual float reach(__m128 const &direction) const
	{
		return list().c_havok_shape_collection::havok_collection_get_maximum_projection(&direction);
	}
	/* Returns a nonzero result if the ray hits any child accepted by the ray's filter.
	   Without a filter, the ray tests every child.
	   cast_ray visits every accepted child and records the last key that reports a hit.
	   collect_hit passes the collector to every accepted child.
	   Both queries require a nonempty list because they start at child zero. */
	virtual c_havok_ray_test_result cast_ray(
		s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
	{
		return list().c_havok_shape_collection::havok_collection_cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
	{
		list().c_havok_shape_collection::havok_collection_collect_ray_hits(
			(s_havok_collection_ray_input const *)ray,
			(s_havok_collection_ray_body const *)body, collector);
	}
	virtual long child_count() { return children.size; }
	/* Returns zero as the first child key, even for an empty list.
	   Keys are child indices. next_key returns NONE after the last child. */
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return list().next((int)index); }
	/* Returns the existing child and leaves storage untouched. */
	virtual void const *make_shape(dword index, void *storage) const
	{
		return list().c_havok_shape_list::make_shape(index, storage);
	}
	/* Returns the collision filter key for the child at index.
	   get_child uses the same index to return the shape. */
	virtual long get_child_collision_filter(long index) const
	{
		return list().c_havok_shape_list::get_child_collision_filter(index);
	}
	virtual void const *get_child(long index) const
	{
		return list().c_havok_shape_list::havok_shape_list_get_child(index);
	}
	virtual void unused_callback(long unused) {} /* does nothing, and nothing in the source calls it */

private:
	c_havok_shape_list const &list() const { return *(c_havok_shape_list const *)this; }
};

CHECK_LAYOUT(offsetof(c_physics_shape_list, children) == offsetof(c_havok_shape_list_storage, pairs));
CHECK_LAYOUT(offsetof(c_physics_shape_list, children.size) == offsetof(c_havok_shape_list, count));
CHECK_LAYOUT(offsetof(c_physics_shape_list, children.embedded) == offsetof(c_havok_shape_list, inline_children));
CHECK_SIZE(c_physics_shape_list, k_physics_shape_list_size);

#endif
