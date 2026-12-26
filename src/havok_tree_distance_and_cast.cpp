// @flags /O2 /GL- /GX
// Closest point queries and linear casts use the tree to limit detailed tests to nearby children.
// Direct queries filter the child keys and select a test for each pair of shape types.
// A tree agent can reuse its child agents for closest point queries.
// Timing marks separate the tree search from the individual tests.
#include "havok_referenced_objects.h"
#include "physics_allocator.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_timer_marks.h"
#include "havok_agent_queries.h"
#include "havok_relative_bounds.h"
#include <xmmintrin.h>
#include "havok_tree_distance_and_cast.h"

// Each mark records the low 32 bits of the time stamp counter while the buffer has room.
__forceinline void havok_timer_add_mark(char const *label)
{
	s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor;
	bool const room = (char *)mark < g_havok_timing_buffer_limit;
	if (room)
	{
		mark->label = label;
		unsigned long time;
		__asm
		{
			rdtsc
			mov time, eax
		}
		mark->time = time;
		g_havok_timing_buffer_cursor = (char *)(mark + 1);
	}
}

// The inverse product puts the first body in the tree's frame for the bounds query.
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct s_havok_distance_side_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

typedef s_havok_relative_bounds s_havok_part_search_box;

// The first 128 keys fit in the caller's buffer. The high bit marks storage the array must not free.
struct s_havok_key_array_base
{
	long *data;
	long size;
	long capacity_and_flags;

	s_havok_key_array_base(long *buffer, unsigned long capacity)
		: data(buffer), size(0), capacity_and_flags(capacity | 0x80000000) {}
	~s_havok_key_array_base()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			havok_allocator()->release(data,
				(capacity_and_flags & 0x7fffffff) * 4, 0x12);
		}
	}
};

struct s_havok_key_array_with_buffer : s_havok_key_array_base
{
	long storage[128];

	s_havok_key_array_with_buffer() : s_havok_key_array_base(storage, 128) {}
};

class c_havok_distance_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long kind() const { return 0; }
	virtual void bounds(c_query_transform const *transform, float tolerance, s_havok_part_search_box *out) const {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void overlapping_keys(s_havok_part_search_box const *bounds, s_havok_key_array_with_buffer *keys) const {}

	// The collection can build the requested child in the caller's buffer.
	virtual c_havok_distance_shape_view const *part(long key, char *buffer) const { return 0; }
};

// The tree supplies candidate keys and the collection supplies their shapes.
class c_havok_distance_tree_shape : public c_havok_distance_shape_view
{
public:
	long field_4;
	long field_8;
	c_havok_distance_shape_view const *container;
};

// The filter returns its one-byte answer through a hidden pointer.
class c_havok_part_filter_answer
{
public:
	c_havok_part_filter_answer() {}

	char value;
};

struct s_havok_distance_query_input;

class c_havok_part_filter
{
public:
	virtual c_havok_part_filter_answer accepts(s_havok_distance_query_input const *input,
		s_havok_child_query_body const *other, s_havok_child_query_body const *container_body,
		c_havok_distance_shape_view const *container, long key) const = 0;
};

typedef void (__cdecl *t_havok_closest_points_query)(s_havok_child_query_body const *a,
	s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);

// The optional second collector receives contacts at the start of the cast.
typedef void (__cdecl *t_havok_linear_cast_query)(s_havok_child_query_body const *a,
	s_havok_child_query_body const *b, s_havok_distance_query_input const *input,
	void *collector, void *second_collector);

// The type flags and the tables for agent creation and penetration tests precede these tables.
// The first shape's type selects the row and the child's type selects the column.
struct s_havok_distance_and_cast_table
{
	char unknown0[0x218c];
	t_havok_closest_points_query closest_point_handlers[32][32];
	t_havok_linear_cast_query linear_cast_handlers[32][32];
};

struct s_havok_distance_query_input
{
	s_havok_distance_and_cast_table *dispatcher;
	c_havok_part_filter *filter;
	float tolerance;
};

class c_havok_nearest_part_container
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual c_havok_nearest_part_container const *part(long key, char *buffer) const { return 0; }
};

// Slot 2 runs the closest point query for a single child.
class c_havok_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2(void const *a, void const *b, void const *input, void *collector) {}
};

struct s_havok_nearest_part_side
{
	c_havok_nearest_part_container const *shape;
	long key;
	void const *placement;
	void const *parent;
};

// The search box covers the first shape's entire path in the tree's frame.
// Only children that pass the filter take part in the cast.
// @retail 0x2ea640
void __cdecl havok_tree_query_linear_cast(void const *other_body, void const *tree_body, void const *cast_input, void *collector, void *start_collector)
{
	s_havok_child_query_body const *a = (s_havok_child_query_body const *)other_body;
	s_havok_child_query_body const *b = (s_havok_child_query_body const *)tree_body;
	s_havok_distance_query_input const *input = (s_havok_distance_query_input const *)cast_input;
	havok_timer_add_mark("LtBvTree");
	s_havok_relative_bounds bounds;
	havok_compute_swept_bounds(a, b, input, &bounds);
	c_havok_distance_tree_shape const *tree = (c_havok_distance_tree_shape const *)b->shape;
	s_havok_key_array_with_buffer keys;
	tree->overlapping_keys(&bounds, &keys);
	havok_timer_add_mark("StNarrowPhase");
	long const kind_a = ((c_havok_distance_shape_view const *)a->shape)->kind();
	s_havok_child_query_body child;
	long const *key = keys.data;
	long const *const end = key + keys.size;
	c_havok_distance_shape_view const *container = tree->container;
	child.parent = b;
	child.placement = b->placement;
	__declspec(align(16)) char buffer[0x100];
	for (; key != end; ++key)
	{
		if (input->filter->accepts(input, a, b, container, *key).value)
		{
			c_havok_distance_shape_view const *shape = container->part(*key, buffer);
			s_havok_child_shape_key const geometry = { shape, *key };
			static_cast<s_havok_child_shape_key &>(child) = geometry;
			long const kind_b = shape->kind();
			t_havok_linear_cast_query query = input->dispatcher->linear_cast_handlers[kind_a][kind_b];
			query(a, &child, input, collector, start_collector);
		}
	}
	havok_timer_add_mark("lt");
}

struct s_havok_nearest_agent_array
{
	s_havok_part_agent_entry *data;
	long size;
};

inline s_havok_part_agent_entry *havok_nearest_agents_end(s_havok_nearest_agent_array &array)
{
	return array.data + array.size;
}

// Each cached entry retains a key and an agent. The collection supplies the current child
// shape for the distance test.
// @retail 0x2ea830
void c_havok_tree_closest_points::havok_tree_agent_closest_points(
	void const *other_body, void const *tree_body, void const *input, void *collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	havok_timer_try_append("StNarrowPhase");
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_nearest_agents_end(*(s_havok_nearest_agent_array *)&entries);
	s_havok_child_query_body const *container_body = (s_havok_child_query_body const *)tree_body;
	s_havok_child_query_body part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_havok_nearest_part_container const *container =
		(c_havok_nearest_part_container const *)((c_havok_distance_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		c_havok_nearest_part_container const *shape = container->part(entry->key, buffer);
		s_havok_child_shape_key const geometry = { shape, entry->key };
		static_cast<s_havok_child_shape_key &>(part) = geometry;
		entry->agent->slot_2(other_body, &part, input, collector);
	}
	havok_timer_try_append("lt");
}

// A direct query expands the first shape's bounds by the query tolerance in the tree's frame.
// It requests a child shape only after the key passes the filter.
// @retail 0x2ea940
void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *other_body, s_havok_child_query_body const *tree_body, s_havok_distance_query_input const *input, void *collector)
{
	havok_timer_add_mark("LtBvTree");
	c_query_transform a_in_b;
	c_query_transform const *transform_b = &((s_havok_distance_side_placement const *)tree_body->placement)->transform;
	c_query_transform const *transform_a = &((s_havok_distance_side_placement const *)other_body->placement)->transform;
	a_in_b.inverse_product(transform_b, transform_a);
	s_havok_part_search_box bounds;
	((c_havok_distance_shape_view const *)other_body->shape)->bounds(&a_in_b, input->tolerance, &bounds);
	c_havok_distance_tree_shape const *tree = (c_havok_distance_tree_shape const *)tree_body->shape;
	s_havok_key_array_with_buffer keys;
	tree->overlapping_keys(&bounds, &keys);
	havok_timer_add_mark("StNarrowPhase");
	long const kind_a = ((c_havok_distance_shape_view const *)other_body->shape)->kind();
	{
		s_havok_child_query_body child;
		long const *key = keys.data;
		long const *const end = key + keys.size;
		child.parent = tree_body;
		child.placement = tree_body->placement;
		c_havok_distance_shape_view const *container = tree->container;
		__declspec(align(16)) char buffer[0x100];
		for (; key != end; ++key)
		{
			if (input->filter->accepts(input, other_body, tree_body, container, *key).value)
			{
				c_havok_distance_shape_view const *shape = container->part(*key, buffer);
				s_havok_child_shape_key const geometry = { shape, *key };
				static_cast<s_havok_child_shape_key &>(child) = geometry;
				long const kind_b = shape->kind();
				t_havok_closest_points_query query = input->dispatcher->closest_point_handlers[kind_a][kind_b];
				query(other_body, &child, input, collector);
			}
		}
	}
	havok_timer_add_mark("lt");
}
