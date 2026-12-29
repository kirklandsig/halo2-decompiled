// @flags /Od /Ob1 /GL- /GX /GF
// Penetration queries test a body against the children of a tree shape.
// physlib_tree_agent_penetrations updates the collision agent for each nearby child
// and asks it to test the pair for overlap.
// physlib_tree_query_penetrations has no agents and takes the test for each child from the dispatcher.
// Each key identifies one child. The collector receives overlapping pairs.
// The collector can stop either query after any child test. Timing marks separate the tree search
// ("LtBvTree") from the individual tests ("StNarrowPhase"). physlib_timer_marks.h explains their labels.
#include "physlib_agent_queries.h"
#include "physlib_agent_table.h"
#include "physlib_dispatcher_views.h"
#include "layout_checks.h"
#include "physlib_query_flags.h"
#include "physlib_timer_marks.h"
#include "physlib_relative_bounds.h"
#include "physlib_tree_overlap.h"
#include "physlib_tree_commands.h"
#include "render_visibility_lists.h"
#include "physlib_memory_pools.h"
#include "physlib_default_construction.h"

// The queries use s_node::get_link to read the tree's child collection.
// The pointer at offset 0xc is parent in s_node and child in c_shape_reference in physlib_tree_shape.h.
// The same instruction reads either pointer. The unoptimized queries call the shared getter.
#include "query_node.h"

// Both queries test the stop byte through the pointer the collector returns.
typedef unsigned char byte;

// The timing buffer check uses a temporary flag to match the original's code.
struct s_physlib_timer_has_room : s_flag_byte
{
	s_physlib_timer_has_room()
	{
		set((char *)g_physlib_timing_buffer_cursor < g_physlib_timing_buffer_limit);
	}
};

// A timing mark records the label and the low 32 bits of the time stamp counter.
#define PHYSLIB_ADD_TIMER(text) \
	{ \
		if (s_physlib_timer_has_room().is_set()) \
		{ \
			s_physlib_timer_mark *mark = (s_physlib_timer_mark *)g_physlib_timing_buffer_cursor; \
			mark->label = text; \
			unsigned long time; \
			__asm { rdtsc } \
			__asm { mov time, eax } \
			mark->time = time; \
			g_physlib_timing_buffer_cursor = (char *)(mark + 1); \
		} \
	}

// This view stands for every shape in the queries: the first shape, the tree, its child collection and a child.
// The queries ask the first shape and a child for kind, the tree for overlapping_keys and the collection for
// part. The other names hold the places of the methods of c_physlib_tree_shape. overlapping_keys is its
// query_bounds. The collection has other methods in some of those places.
class c_physlib_overlap_shape_view
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hits_slot() {}
	virtual void query_sphere_slot() {}
	virtual void query_box_slot() {}
	virtual void overlapping_keys(s_physlib_relative_bounds const *bounds, void *keys) const {}

	// Returns the child shape for the given key. The collection can build it in the caller's buffer.
	virtual c_physlib_overlap_shape_view const *part(long key, char *buffer) const { return 0; }
};

// One side of a tested pair: a shape, its key in the parent, its placement and the parent. This is a view of
// s_physlib_child_query_body. Each child uses the tree body's placement and keeps a link to that body as its parent.
struct s_physlib_overlap_query_side
{
	c_physlib_overlap_shape_view const *shape;
	long key;
	void const *placement;
	s_physlib_overlap_query_side const *parent;

	void set_part(long part_key, c_physlib_overlap_shape_view const *part_shape)
	{
		shape = part_shape;
		key = part_key;
	}
};

inline c_physlib_overlap_shape_view const *physlib_query_side_get_shape(void const *side)
{
	return ((s_physlib_overlap_query_side const *)side)->shape;
}

// This view of c_physlib_part_agent ends with its penetration query.
class c_physlib_overlap_part_agent
{
public:
	virtual void destructor_slot() {}
	virtual void query(void const *a, void const *b, void const *input, void *collector) {}
};

// This view of s_physlib_part_agent_entry calls only the penetration query.
struct s_physlib_overlap_agent_entry
{
	long key;
	long unused_word; // Neither set nor read, as in s_physlib_part_agent_entry.
	c_physlib_overlap_part_agent *agent;
};

struct s_physlib_overlap_agent_array
{
	s_physlib_overlap_agent_entry *data;
	long size;

	s_physlib_overlap_agent_entry *end() const
	{
		return data + size;
	}
};

struct s_physlib_overlap_agent_list
{
	char agent_header[0xc];
	s_physlib_overlap_agent_array entries;
};

// Brings the agents of nearby children up to date and asks each to test for penetration. The update gives
// filtered children the shared empty agent. The loop can then query every entry without checking the filter again.
// @retail 0x2eab70
void c_physlib_tree_penetration_query::physlib_tree_agent_penetrations(
	void const *other_body, void const *tree_body, void const *input, void *collector)
{
	PHYSLIB_ADD_TIMER("LtBvTree");
	// The updater and the list of child agents are two views of this tree agent.
	((c_physlib_tree_overlap_updater *)this)->physlib_tree_agent_update_overlaps(other_body, tree_body, input,
		physlib_create_pair_agent);
	PHYSLIB_ADD_TIMER("StNarrowPhase");
	s_physlib_overlap_agent_entry *entry = ((s_physlib_overlap_agent_list *)this)->entries.data;
	s_physlib_overlap_agent_entry *const end = ((s_physlib_overlap_agent_list *)this)->entries.end();
	s_physlib_overlap_query_side part;
	part.parent = (s_physlib_overlap_query_side const *)tree_body;
	part.placement = ((s_physlib_overlap_query_side const *)tree_body)->placement;
	// The shared getter reads c_shape_reference::child here.
	s_node const *tree = (s_node const *)((s_physlib_overlap_query_side const *)tree_body)->shape;
	c_physlib_overlap_shape_view const *container = (c_physlib_overlap_shape_view const *)tree->get_link(); // the child collection
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	while (entry != end)
	{
		c_physlib_overlap_shape_view const *child = container->part(entry->key, buffer);
		part.set_part(entry->key, child);
		entry->agent->query(other_body, &part, input, collector);
		byte stop;
		if (((s_flag_byte *)((c_physlib_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
		{
			break;
		}
		entry++;
	}
	PHYSLIB_ADD_TIMER("lt");
}

typedef void (__cdecl *t_physlib_penetration_query)(void const *a, void const *b, void const *input, void *collector);

// This view of s_physlib_collision_dispatcher names the table of penetration tests, which follows the type flags
// and the table for agent creation. The first shape's type selects the row and the child's type the column.
struct s_physlib_penetration_table
{
	char dispatcher_header_and_creation_table[offsetof(s_physlib_agent_reset_view, penetration)];
	t_physlib_penetration_query queries[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

// The filter writes its one-byte answer to out and returns that address.
class c_physlib_overlap_part_filter
{
public:
	virtual byte *allowed(byte *out, void const *input, void const *a, void const *b, c_physlib_overlap_shape_view const *container, long key) const { return out; }
};

struct s_physlib_penetration_query_input
{
	s_physlib_penetration_table *dispatcher;
	c_physlib_overlap_part_filter *filter;
};

// This view of c_physlib_memory_allocator has only the method that takes a block back.
class c_physlib_key_block_allocator
{
public:
	virtual void allocate_slot() {}
	virtual void deallocate_slot() {}
	virtual void allocate_aligned_slot() {}
	virtual void deallocate_aligned_slot() {}
	virtual void allocate_block_slot() {}
	virtual void release(void *block, long size, long tag) {}
};

inline void physlib_key_array_free(long *data, long count)
{
	c_physlib_key_block_allocator *allocator = (c_physlib_key_block_allocator *)physlib_get_memory_allocator();
	allocator->release(data, count * sizeof(long), k_physlib_array_block_tag);
}

inline long physlib_key_array_inline_capacity()
{
	return k_physlib_tree_inline_key_count;
}

// The keys of the children that the tree search finds. The tree's overlapping_keys method fills this array and
// s_physlib_key_array_with_buffer in physlib_tree_distance_and_cast.cpp alike. The capacity word is unsigned here.
// The destructor frees the block only if the array has outgrown its own storage.
struct s_physlib_overlap_key_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[k_physlib_tree_inline_key_count];

	s_physlib_overlap_key_array() : data(storage), size(0), capacity_and_flags(physlib_key_array_inline_capacity() | k_physlib_array_unowned_flag) {}
	__forceinline ~s_physlib_overlap_key_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			physlib_key_array_free(data, capacity_and_flags & k_physlib_array_capacity_mask);
		}
	}
};

// Tests a body for penetration of each nearby child without a tree agent. The first shape's bounds in the
// tree's frame select candidate keys. For each key that passes the filter, the dispatcher supplies a
// penetration test without creating a child agent.
// @retail 0x2ead90
void __cdecl physlib_tree_query_penetrations(void const *other_body, void const *tree_body, void const *input, void *collector)
{
	PHYSLIB_ADD_TIMER("LtBvTree");
	s_physlib_relative_bounds bounds;
	// The empty constructor call matches the original. The bounds calculation fills the box.
	physlib_noop_constructor(&bounds);
	physlib_compute_relative_bounds(other_body, tree_body, input, &bounds);
	c_physlib_overlap_shape_view const *tree = ((s_physlib_overlap_query_side const *)tree_body)->shape;
	s_physlib_overlap_key_array keys;
	tree->overlapping_keys(&bounds, &keys);
	PHYSLIB_ADD_TIMER("StNarrowPhase");
	long const kind_a = physlib_query_side_get_shape(other_body)->kind();
	long *key = keys.data;
	long *const end = keys.data + keys.size;
	s_physlib_overlap_query_side part;
	part.parent = (s_physlib_overlap_query_side const *)tree_body;
	part.placement = ((s_physlib_overlap_query_side const *)tree_body)->placement;
	// The shared getter reads c_shape_reference::child here.
	c_physlib_overlap_shape_view const *container = (c_physlib_overlap_shape_view const *)((s_node const *)tree)->get_link(); // the child collection
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	while (key != end)
	{
		byte allowed;
		if (((s_flag_byte *)((s_physlib_penetration_query_input const *)input)->filter->allowed(
			&allowed, input, other_body, tree_body, container, *key))->is_set())
		{
			c_physlib_overlap_shape_view const *child = container->part(*key, buffer);
			part.set_part(*key, child);
			long const kind_b = child->kind();
			t_physlib_penetration_query query = ((s_physlib_penetration_query_input const *)input)->dispatcher->queries[kind_a][kind_b];
			query(other_body, &part, input, collector);
			byte stop;
			if (((s_flag_byte *)((c_physlib_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
			{
				break;
			}
		}
		key++;
	}
	PHYSLIB_ADD_TIMER("lt");
}
