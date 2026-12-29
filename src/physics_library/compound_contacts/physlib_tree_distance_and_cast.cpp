// @flags /O2 /GL- /GX
// Closest point queries and linear casts use the tree to limit detailed tests to nearby children.
// A key identifies a child within the collection. A collector receives the hits.
// physlib_tree_query_linear_cast and physlib_tree_query_closest_points work directly. They filter the child
// keys and select a test for each pair of shape types. A collision agent is an object that tests one pair of
// bodies and stays from query to query. physlib_tree_agent_closest_points is the query of a tree agent, which
// keeps an agent for each nearby child and reuses it.
// Timing marks separate the tree search ("LtBvTree") from the individual tests ("StNarrowPhase").
// physlib_timer_marks.h explains their labels.
#include "physlib_referenced_objects.h"
#include "physics_allocator.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_timer_marks.h"
#include "physlib_agent_queries.h"
#include "physlib_agent_table.h"
#include "physlib_dispatcher_views.h"
#include "layout_checks.h"
#include "physlib_relative_bounds.h"
#include "physlib_query_transform.h"
#include "physlib_tree_commands.h"
#include <xmmintrin.h>
#include "physlib_tree_distance_and_cast.h"

// Appends a labeled timing mark if the buffer has room. The mark records the low 32 bits
// of the time stamp counter.
__forceinline void physlib_timer_add_mark(char const *label)
{
	s_physlib_timer_mark *mark = (s_physlib_timer_mark *)g_physlib_timing_buffer_cursor;
	bool const room = (char *)mark < g_physlib_timing_buffer_limit;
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
		g_physlib_timing_buffer_cursor = (char *)(mark + 1);
	}
}

// The keys of the children that the tree search finds. The tree's overlapping_keys method fills this array
// and s_physlib_overlap_key_array alike. The capacity word is signed here. The destructor releases the block
// only if the array has outgrown the caller's buffer and owns a block of its own.
struct s_physlib_key_array_base
{
	long *data;
	long size;
	long capacity_and_flags;

	s_physlib_key_array_base(long *buffer, unsigned long capacity)
		: data(buffer), size(0), capacity_and_flags(capacity | k_physlib_array_unowned_flag) {}
	~s_physlib_key_array_base()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			physlib_allocator()->release(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * (long)sizeof(long), k_physlib_array_block_tag);
		}
	}
};

struct s_physlib_key_array_with_buffer : s_physlib_key_array_base
{
	long storage[k_physlib_tree_inline_key_count];

	s_physlib_key_array_with_buffer() : s_physlib_key_array_base(storage, k_physlib_tree_inline_key_count) {}
};

// This view stands for every shape in the queries: the first shape, the tree, its child collection and a child.
// The queries ask the first shape for kind and bounds, a child for kind, the tree for overlapping_keys and the
// collection for part. The other names hold the places of the methods of c_physlib_tree_shape. overlapping_keys
// is its query_bounds. The collection has other methods in some of those places.
class c_physlib_distance_shape_view
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
	virtual void bounds(c_query_transform const *transform, float tolerance, s_physlib_relative_bounds *out) const {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hits_slot() {}
	virtual void query_sphere_slot() {}
	virtual void query_box_slot() {}
	virtual void overlapping_keys(s_physlib_relative_bounds const *bounds, s_physlib_key_array_with_buffer *keys) const {}

	// Returns the child shape for the given key. The collection can build it in the caller's buffer.
	virtual c_physlib_distance_shape_view const *part(long key, char *buffer) const { return 0; }
};

// The tree supplies candidate keys and the collection supplies their shapes.
class c_physlib_distance_tree_shape : public c_physlib_distance_shape_view
{
public:
	long reference_data; // Block size and reference count.
	long user_value;
	c_physlib_distance_shape_view const *container;
};

// The filter returns its one-byte answer through a hidden pointer.
class c_physlib_part_filter_answer
{
public:
	c_physlib_part_filter_answer() {}

	char value;
};

struct s_physlib_distance_query_input;

class c_physlib_part_filter
{
public:
	virtual c_physlib_part_filter_answer accepts(s_physlib_distance_query_input const *input,
		s_physlib_child_query_body const *other, s_physlib_child_query_body const *container_body,
		c_physlib_distance_shape_view const *container, long key) const = 0;
};

typedef void (__cdecl *t_physlib_closest_points_query)(s_physlib_child_query_body const *other_body,
	s_physlib_child_query_body const *child_body, s_physlib_distance_query_input const *input, void *collector);

// The optional second collector receives contacts at the start of the cast.
typedef void (__cdecl *t_physlib_linear_cast_query)(s_physlib_child_query_body const *other_body,
	s_physlib_child_query_body const *child_body, s_physlib_distance_query_input const *input,
	void *collector, void *start_collector);

// This view of s_physlib_collision_dispatcher names the tables for closest points and linear casts. The type
// flags and the tables for agent creation and penetration tests precede them.
// The first shape's type selects the row and the child's type selects the column.
struct s_physlib_distance_and_cast_table
{
	char dispatcher_header_and_first_two_tables[offsetof(s_physlib_agent_reset_view, closest)];
	t_physlib_closest_points_query closest_point_handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
	t_physlib_linear_cast_query linear_cast_handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

// The start of the input of both queries. The input of a cast goes on with the path, which
// physlib_compute_swept_bounds reads.
struct s_physlib_distance_query_input
{
	s_physlib_distance_and_cast_table *dispatcher;
	c_physlib_part_filter *filter;
	float tolerance;
};

// Casts the first shape along its path against the tree's children. The search box covers the entire
// path in the tree's frame. Only children that pass the filter take part in the cast.
// @retail 0x2ea640
void __cdecl physlib_tree_query_linear_cast(void const *other_body, void const *tree_body, void const *cast_input, void *collector, void *start_collector)
{
	s_physlib_child_query_body const *moving_body = (s_physlib_child_query_body const *)other_body;
	s_physlib_child_query_body const *tree_side = (s_physlib_child_query_body const *)tree_body;
	s_physlib_distance_query_input const *input = (s_physlib_distance_query_input const *)cast_input;
	physlib_timer_add_mark("LtBvTree");
	s_physlib_relative_bounds bounds;
	physlib_compute_swept_bounds(moving_body, tree_side, input, &bounds);
	c_physlib_distance_tree_shape const *tree = (c_physlib_distance_tree_shape const *)tree_side->shape;
	s_physlib_key_array_with_buffer keys;
	tree->overlapping_keys(&bounds, &keys);
	physlib_timer_add_mark("StNarrowPhase");
	long const kind_a = ((c_physlib_distance_shape_view const *)moving_body->shape)->kind();
	s_physlib_child_query_body child;
	long const *key = keys.data;
	long const *const end = key + keys.size;
	c_physlib_distance_shape_view const *container = tree->container;
	child.parent = tree_side;
	child.placement = tree_side->placement;
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	for (; key != end; ++key)
	{
		if (input->filter->accepts(input, moving_body, tree_side, container, *key).value)
		{
			c_physlib_distance_shape_view const *shape = container->part(*key, buffer);
			s_physlib_child_shape_key const geometry = { shape, *key };
			static_cast<s_physlib_child_shape_key &>(child) = geometry;
			long const kind_b = shape->kind();
			t_physlib_linear_cast_query query = input->dispatcher->linear_cast_handlers[kind_a][kind_b];
			query(moving_body, &child, input, collector, start_collector);
		}
	}
	physlib_timer_add_mark("lt");
}

// Brings the list of nearby children up to date and asks each child's agent to report its closest points
// to the collector. Each entry of the list keeps a key and an agent. The collection supplies the child's
// shape anew for each test.
// @retail 0x2ea830
void c_physlib_tree_closest_points::physlib_tree_agent_closest_points(
	void const *other_body, void const *tree_body, void const *input, void *collector)
{
	physlib_timer_try_append("LtBvTree");
	// The updater and the closest point query share the same list of child agents.
	((c_physlib_tree_overlap_updater *)this)->physlib_tree_agent_update_overlaps(other_body, tree_body, input,
		physlib_create_pair_agent);
	physlib_timer_try_append("StNarrowPhase");
	s_physlib_part_agent_entry const *entry = children.data;
	s_physlib_part_agent_entry const *const end = physlib_part_agents_end(children);
	s_physlib_child_query_body const *container_body = (s_physlib_child_query_body const *)tree_body;
	s_physlib_child_query_body part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_physlib_distance_shape_view const *container =
		((c_physlib_distance_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	for (; entry != end; entry++)
	{
		c_physlib_distance_shape_view const *shape = container->part(entry->key, buffer);
		s_physlib_child_shape_key const geometry = { shape, entry->key };
		static_cast<s_physlib_child_shape_key &>(part) = geometry;
		entry->agent->get_closest_points(other_body, &part, input, collector);
	}
	physlib_timer_try_append("lt");
}

// Reports closest points between the first shape and each nearby child without a tree agent. The search box
// is the first shape's bounds in the tree's frame, expanded by the query tolerance. The collection supplies
// a child shape only after the key passes the filter.
// @retail 0x2ea940
void __cdecl physlib_tree_query_closest_points(s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *tree_body, s_physlib_distance_query_input const *input, void *collector)
{
	physlib_timer_add_mark("LtBvTree");
	c_query_transform a_in_b;
	c_query_transform const *transform_b = &((s_physlib_query_placement const *)tree_body->placement)->transform;
	c_query_transform const *transform_a = &((s_physlib_query_placement const *)other_body->placement)->transform;
	a_in_b.inverse_product(transform_b, transform_a);
	s_physlib_relative_bounds bounds;
	((c_physlib_distance_shape_view const *)other_body->shape)->bounds(&a_in_b, input->tolerance, &bounds);
	c_physlib_distance_tree_shape const *tree = (c_physlib_distance_tree_shape const *)tree_body->shape;
	s_physlib_key_array_with_buffer keys;
	tree->overlapping_keys(&bounds, &keys);
	physlib_timer_add_mark("StNarrowPhase");
	long const kind_a = ((c_physlib_distance_shape_view const *)other_body->shape)->kind();
	{
		s_physlib_child_query_body child;
		long const *key = keys.data;
		long const *const end = key + keys.size;
		child.parent = tree_body;
		child.placement = tree_body->placement;
		c_physlib_distance_shape_view const *container = tree->container;
		__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
		for (; key != end; ++key)
		{
			if (input->filter->accepts(input, other_body, tree_body, container, *key).value)
			{
				c_physlib_distance_shape_view const *shape = container->part(*key, buffer);
				s_physlib_child_shape_key const geometry = { shape, *key };
				static_cast<s_physlib_child_shape_key &>(child) = geometry;
				long const kind_b = shape->kind();
				t_physlib_closest_points_query query = input->dispatcher->closest_point_handlers[kind_a][kind_b];
				query(other_body, &child, input, collector);
			}
		}
	}
	physlib_timer_add_mark("lt");
}
