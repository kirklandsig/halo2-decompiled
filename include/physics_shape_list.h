// Havok (third-party physics library): a shape made of a list of child shapes, allocated at run time, and the
// array it keeps them in. It holds a reference to each child.
#ifndef PHYSICS_SHAPE_LIST_H
#define PHYSICS_SHAPE_LIST_H

#include "havok_growable_array.h"
#include "shape_user_value.h"
#include "allocated_shape_queries.h"
#include "shape_child_list.h"
#include <stddef.h>

// a child shape and the object that filters its collisions
struct s_havok_referenced_child
{
	union { c_havok_referenced_object *retained_object; c_havok_referenced_object *object; };
	c_havok_referenced_object *collision_filter;
};

typedef s_havok_referenced_child s_havok_child_filter_pair;

ELEMENTS_2D91D0(havok_child_pairs, s_havok_child_filter_pair);
ELEMENTS_2D91D0(havok_shape_references, c_havok_referenced_object *);

// the description a list is built from or fills: its user value, its shapes and their filters
struct s_havok_shape_list_info
{
	union { long user_value; s_havok_shape_description_header shape_info; };
	havok_shape_references child_shapes;
	havok_shape_references child_filters;
};

// The list as the functions that fill its description and set its children see it.
class c_havok_shape_list_storage : public c_havok_shape_user_value
{
public:
	havok_child_pairs pairs;

	void havok_shape_list_export_entries(s_havok_shape_list_info *lists) const;
	void havok_shape_list_set_children(c_havok_referenced_object **first, long count, c_havok_referenced_object **second);
};

class c_havok_reference_counted;

// An array with room for four children in itself. The high bit of capacity_and_flags says that the memory
// is not the array's to free.
struct s_havok_inline_child_array : havok_child_pairs
{
	s_havok_child_filter_pair embedded[4];

	s_havok_inline_child_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}

	~s_havok_inline_child_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_referenced_child *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_referenced_child), 0x12);
		}
	}
};

// The allocated list. It has the same layout as the list that lies in a tag (c_havok_shape_list) and uses
// that one's queries.
class c_physics_shape_list : public c_shape_query_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)
	s_havok_inline_child_array children;

	c_physics_shape_list(c_havok_reference_counted **shapes, long count);
	c_physics_shape_list(s_havok_shape_list_info const *lists);
	virtual ~c_physics_shape_list();

	virtual void *v3() { return ((c_havok_shape_list *)this)->c_havok_shape_list::v3(); }
	virtual long shape_kind() const { return 10; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
	{
		list().c_havok_shape_list::get_bounds((__m128 const *)transform, tolerance, out);
	}
	virtual float reach(__m128 const &direction) const
	{
		return list().c_havok_shape_collection::havok_collection_get_maximum_projection(&direction);
	}
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
	{
		return list().c_havok_shape_collection::havok_collection_cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
	{
		list().c_havok_shape_collection::havok_collection_collect_ray_hits((s_havok_collection_ray_input const *)ray, (s_havok_collection_ray_body const *)body, collector);
	}
	virtual long child_count() { return children.size; }
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return list().next((int)index); }
	virtual void const *make_shape(dword index, void *storage) const
	{
		return list().c_havok_shape_list::make_shape(index, storage);
	}
	virtual long slot_14(long index) const { return list().c_havok_shape_list::slot_14(index); }
	virtual void const *slot_15(long index) const { return list().c_havok_shape_list::havok_shape_list_get_child(index); }
	virtual void slot_16(long) {}

private:
	c_havok_shape_list const &list() const { return *(c_havok_shape_list const *)this; }
};

typedef char assert_allocated_list_array[offsetof(c_physics_shape_list, children) == offsetof(c_havok_shape_list_storage, pairs) ? 1 : -1];
typedef char assert_allocated_list_count[offsetof(c_physics_shape_list, children.size) == offsetof(c_havok_shape_list, count) ? 1 : -1];
typedef char assert_allocated_list_storage[offsetof(c_physics_shape_list, children.embedded) == offsetof(c_havok_shape_list, inline_children) ? 1 : -1];
typedef char assert_allocated_list_size[sizeof(c_physics_shape_list) == 0x38 ? 1 : -1];

#endif
