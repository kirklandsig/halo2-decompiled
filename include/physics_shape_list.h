#ifndef PHYSICS_SHAPE_LIST_H
#define PHYSICS_SHAPE_LIST_H

#include "growable_array_2d91d0.h"
#include "word_holder_2df1f0.h"
#include "allocated_shape_queries.h"
#include "shape_child_list.h"
#include <stddef.h>

struct child_2fc420
{
	union { referenced_2d88a0 *field_0; referenced_2d88a0 *object; };
	referenced_2d88a0 *field_4;
};

typedef child_2fc420 pair_2fc200;

ELEMENTS_2D91D0(pairs_2fc200, pair_2fc200);
ELEMENTS_2D91D0(references_2fc200, referenced_2d88a0 *);

struct lists_2fc200
{
	union { long field_0; shape_info_2de750 shape_info; };
	references_2fc200 field_4;
	references_2fc200 field_10;
};

// The descriptor exports these pairs through its nonvirtual storage view.
class class_2fc200 : public class_2df1f0
{
public:
	pairs_2fc200 pairs;

	void function_2fc200(lists_2fc200 *lists) const;
	void function_2fc2a0(referenced_2d88a0 **first, long count, referenced_2d88a0 **second);
};

class c_havok_reference_counted;

struct children_2fc420 : pairs_2fc200
{
	pair_2fc200 embedded[4];

	children_2fc420()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}

	~children_2fc420()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			child_2fc420 *block = data;
			g_memory_2d88a0->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(child_2fc420), 0x12);
		}
	}
};

// The allocated list owns its child references and shares the placed list's
// queries. All three lifecycle routines install the 17 slots at 0x455e00.
class c_physics_shape_list : public c_shape_query_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)
	children_2fc420 children;

	c_physics_shape_list(c_havok_reference_counted **shapes, long count);
	c_physics_shape_list(lists_2fc200 const *lists);
	virtual ~c_physics_shape_list();

	virtual void *v3() { return ((list_shape_2fc120 *)this)->list_shape_2fc120::v3(); }
	virtual long shape_kind() const { return 10; }
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
	{
		list().list_shape_2fc120::get_bounds((__m128 const *)transform, tolerance, out);
	}
	virtual float reach(__m128 const &direction) const
	{
		return list().container_2fbcc0::function_2fbdc0(&direction);
	}
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const
	{
		return list().container_2fbcc0::function_2fbb70(ray, hit);
	}
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
	{
		list().container_2fbcc0::function_2fbe90((ray_2fbe90 const *)ray, (body_2fbe90 const *)body, collector);
	}
	virtual long child_count() { return children.size; }
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return list().next((int)index); }
	virtual void const *make_shape(dword index, void *storage) const
	{
		return list().list_shape_2fc120::make_shape(index, storage);
	}
	virtual long slot_14(long index) const { return list().list_shape_2fc120::slot_14(index); }
	virtual void const *slot_15(long index) const { return list().list_shape_2fc120::function_2fc1f0(index); }
	virtual void slot_16(long) {}

private:
	list_shape_2fc120 const &list() const { return *(list_shape_2fc120 const *)this; }
};

typedef char assert_allocated_list_array[offsetof(c_physics_shape_list, children) == offsetof(class_2fc200, pairs) ? 1 : -1];
typedef char assert_allocated_list_count[offsetof(c_physics_shape_list, children.size) == offsetof(list_shape_2fc120, count) ? 1 : -1];
typedef char assert_allocated_list_storage[offsetof(c_physics_shape_list, children.embedded) == offsetof(list_shape_2fc120, inline_children) ? 1 : -1];
typedef char assert_allocated_list_size[sizeof(c_physics_shape_list) == 0x38 ? 1 : -1];

#endif
