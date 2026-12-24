// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query of one shape against a shape
// holding a tree of parts: the first shape's bounds, taken into the tree's
// frame, give the keys of the parts they overlap, and every part a filter
// accepts is passed with the first shape to the query function for the two
// kinds. Each phase is marked in the timing stream.
#include "havok_referenced_objects.h"
#include "physics_allocator.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_timer_marks.h"
#include "havok_agent_queries.h"
#include "havok_relative_bounds.h"
#include <xmmintrin.h>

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

// three axes and a position (0x2da4d0)
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

// where a body sits: two vectors, then its transform
struct s_havok_distance_side_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// a box given by its two corners
typedef s_havok_relative_bounds s_havok_part_search_box;

// the keys of the parts a query found, held in place for up to 128 of them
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
	// the shape's kind
	virtual long kind() const { return 0; }
	// the shape's bounds under a transform, widened by a tolerance
	virtual void bounds(c_query_transform const *transform, float tolerance, s_havok_part_search_box *out) const {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	// the keys of the parts whose bounds overlap a box
	virtual void overlapping_keys(s_havok_part_search_box const *bounds, s_havok_key_array_with_buffer *keys) const {}
	// a container's part, built in the buffer given when it must be
	virtual c_havok_distance_shape_view const *part(long key, char *buffer) const { return 0; }
};

// a shape holding a tree over the parts of a container
class c_havok_distance_tree_shape : public c_havok_distance_shape_view
{
public:
	long field_4;
	long field_8;
	c_havok_distance_shape_view const *container;
};

// the one-byte answer of a filter, returned through a hidden pointer
class c_havok_part_filter_answer
{
public:
	c_havok_part_filter_answer() {}

	char value;
};

struct s_havok_distance_query_input;

// whether one part of a container may meet the other side
class c_havok_part_filter
{
public:
	virtual c_havok_part_filter_answer accepts(s_havok_distance_query_input const *input, s_havok_child_query_body const *other, s_havok_child_query_body const *container_body, c_havok_distance_shape_view const *container, long key) const = 0;
};

typedef void (__cdecl *t_havok_closest_points_query)(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);
// a query along a path, which also reports where the sides start touching
typedef void (__cdecl *t_havok_linear_cast_query)(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector, void *second_collector);

// per-kind flags, then tables of query functions indexed by the kinds of the
// two sides
struct s_havok_distance_and_cast_table
{
	char unknown0[0x218c];
	t_havok_closest_points_query closest_point_handlers[32][32];
	t_havok_linear_cast_query linear_cast_handlers[32][32];
};

// a query's input: the dispatcher, the filter and the tolerance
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
	// a container's part, built in the buffer given when it must be
	virtual c_havok_nearest_part_container const *part(long key, char *buffer) const { return 0; }
};

// runs the queries of one part of a pair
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

// the same query along a path: the first shape's bounds, stretched along the
// path, give the parts, and each part a filter accepts is passed on to the
// path query for the two kinds
// @retail 0x2ea640
void __cdecl havok_tree_query_linear_cast(void const *a_, void const *b_, void const *input_, void *collector, void *second_collector)
{
	s_havok_child_query_body const *a = (s_havok_child_query_body const *)a_;
	s_havok_child_query_body const *b = (s_havok_child_query_body const *)b_;
	s_havok_distance_query_input const *input = (s_havok_distance_query_input const *)input_;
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
			query(a, &child, input, collector, second_collector);
		}
	}
	havok_timer_add_mark("lt");
}
// the agent entries and their count, as an array
struct s_havok_nearest_agent_array
{
	s_havok_part_agent_entry *data;
	long size;
};

// one past the last entry
inline s_havok_part_agent_entry *havok_nearest_agents_end(s_havok_nearest_agent_array &array)
{
	return array.data + array.size;
}

// the agents of the tree's parts brought up to date, then each runs its
// query against its part
// @retail 0x2ea830
void c_havok_tree_closest_points::havok_tree_agent_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, b, input, havok_create_pair_agent);
	havok_timer_try_append("StNarrowPhase");
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_nearest_agents_end(*(s_havok_nearest_agent_array *)&entries);
	s_havok_child_query_body const *container_body = (s_havok_child_query_body const *)b;
	s_havok_child_query_body part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_havok_nearest_part_container const *container = (c_havok_nearest_part_container const *)((c_havok_distance_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		c_havok_nearest_part_container const *shape = container->part(entry->key, buffer);
		s_havok_child_shape_key const geometry = { shape, entry->key };
		static_cast<s_havok_child_shape_key &>(part) = geometry;
		entry->agent->slot_2(a, &part, input, collector);
	}
	havok_timer_try_append("lt");
}
// Finds closest points between a tree shape and another shape without a kept agent.
// @retail 0x2ea940
void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector)
{
	havok_timer_add_mark("LtBvTree");
	c_query_transform a_in_b;
	c_query_transform const *transform_b = &((s_havok_distance_side_placement const *)b->placement)->transform;
	c_query_transform const *transform_a = &((s_havok_distance_side_placement const *)a->placement)->transform;
	a_in_b.inverse_product(transform_b, transform_a);
	s_havok_part_search_box bounds;
	((c_havok_distance_shape_view const *)a->shape)->bounds(&a_in_b, input->tolerance, &bounds);
	c_havok_distance_tree_shape const *tree = (c_havok_distance_tree_shape const *)b->shape;
	s_havok_key_array_with_buffer keys;
	tree->overlapping_keys(&bounds, &keys);
	havok_timer_add_mark("StNarrowPhase");
	long const kind_a = ((c_havok_distance_shape_view const *)a->shape)->kind();
	{
		s_havok_child_query_body child;
		long const *key = keys.data;
		long const *const end = key + keys.size;
		child.parent = b;
		child.placement = b->placement;
		c_havok_distance_shape_view const *container = tree->container;
		__declspec(align(16)) char buffer[0x100];
		for (; key != end; ++key)
		{
			if (input->filter->accepts(input, a, b, container, *key).value)
			{
				c_havok_distance_shape_view const *shape = container->part(*key, buffer);
				s_havok_child_shape_key const geometry = { shape, *key };
				static_cast<s_havok_child_shape_key &>(child) = geometry;
				long const kind_b = shape->kind();
				t_havok_closest_points_query query = input->dispatcher->closest_point_handlers[kind_a][kind_b];
				query(a, &child, input, collector);
			}
		}
	}
	havok_timer_add_mark("lt");
}
