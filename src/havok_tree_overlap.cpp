// @flags /Od /Ob1 /GL- /GX /GF
// Penetration queries test a body against the children of a tree shape. The collector
// can stop either query after any child test. Timing marks separate the tree search
// from the individual tests.
#include "havok_agent_queries.h"
#include "havok_query_flags.h"
#include "havok_timer_marks.h"
#include "havok_relative_bounds.h"
#include "havok_tree_overlap.h"
#include "render_visibility_lists.h"
#include "havok_default_construction.h"

// The tree's collection getter shares the code of s_node::get_next_event.
// Both read the pointer at offset 0xc.
#include "query_node.h"

typedef unsigned char byte;

// The collector returns a pointer to a copy of its stop flag.
struct c_havok_collector_stop_flag
{
	byte unknown00[4];
	byte value;

	byte *copy_value(byte *output) const;
};

// The timing buffer check uses a temporary flag to match the original's code.
struct s_havok_timer_has_room : s_flag_byte
{
	s_havok_timer_has_room()
	{
		set((char *)g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit);
	}
};

// A timing mark records the label and the low 32 bits of the time stamp counter.
#define HAVOK_ADD_TIMER(text) \
	{ \
		if (s_havok_timer_has_room().is_set()) \
		{ \
			s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor; \
			mark->label = text; \
			unsigned long time; \
			__asm { rdtsc } \
			__asm { mov time, eax } \
			mark->time = time; \
			g_havok_timing_buffer_cursor = (char *)(mark + 1); \
		} \
	}

class c_havok_overlap_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void overlapping_keys(s_havok_relative_bounds const *bounds, void *keys) const {}

	// The collection can build the requested child in the caller's buffer.
	virtual c_havok_overlap_shape_view const *part(long key, char *buffer) const { return 0; }
};

// Each child uses the tree body's placement and keeps a link to that body as its parent.
struct s_havok_overlap_query_side
{
	c_havok_overlap_shape_view const *shape;
	long key;
	void const *placement;
	s_havok_overlap_query_side const *parent;

	void set_part(long part_key, c_havok_overlap_shape_view const *part_shape)
	{
		shape = part_shape;
		key = part_key;
	}
};

inline c_havok_overlap_shape_view const *havok_query_side_get_shape(void const *side)
{
	return ((s_havok_overlap_query_side const *)side)->shape;
}

class c_havok_overlap_part_agent
{
public:
	virtual void slot_0() {}
	virtual void query(void const *a, void const *b, void const *input, void *collector) {}
};

// This view of s_havok_part_agent_entry calls only the penetration query.
struct s_havok_overlap_agent_entry
{
	long key;
	long field_4;
	c_havok_overlap_part_agent *agent;
};

struct s_havok_overlap_agent_array
{
	s_havok_overlap_agent_entry *data;
	long size;

	s_havok_overlap_agent_entry *end() const
	{
		return data + size;
	}
};

struct s_havok_overlap_agent_list
{
	char unknown0[0xc];
	s_havok_overlap_agent_array entries;
};

// The overlap update gives filtered children the shared empty agent. The loop can then
// query every entry without checking the filter again.
// @retail 0x2eab70
void c_havok_tree_penetration_query::havok_tree_agent_penetrations(
	void const *other_body, void const *tree_body, void const *input, void *collector)
{
	HAVOK_ADD_TIMER("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	HAVOK_ADD_TIMER("StNarrowPhase");
	s_havok_overlap_agent_entry *entry = ((s_havok_overlap_agent_list *)this)->entries.data;
	s_havok_overlap_agent_entry *const end = ((s_havok_overlap_agent_list *)this)->entries.end();
	s_havok_overlap_query_side part;
	part.parent = (s_havok_overlap_query_side const *)tree_body;
	part.placement = ((s_havok_overlap_query_side const *)tree_body)->placement;
	s_node const *tree = (s_node const *)((s_havok_overlap_query_side const *)tree_body)->shape;
	c_havok_overlap_shape_view const *container = (c_havok_overlap_shape_view const *)tree->get_next_event();
	__declspec(align(16)) char buffer[0x100];
	while (entry != end)
	{
		c_havok_overlap_shape_view const *child = container->part(entry->key, buffer);
		part.set_part(entry->key, child);
		entry->agent->query(other_body, &part, input, collector);
		byte stop;
		if (((s_flag_byte *)((c_havok_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
		{
			break;
		}
		entry++;
	}
	HAVOK_ADD_TIMER("lt");
}

typedef void (__cdecl *t_havok_penetration_query)(void const *a, void const *b, void const *input, void *collector);

// The first shape's type selects the row and the child's type selects the column.
struct s_havok_penetration_table
{
	char unknown0[0x118c];
	t_havok_penetration_query queries[32][32];
};

class c_havok_overlap_part_filter
{
public:
	virtual byte *allowed(byte *out, void const *input, void const *a, void const *b, c_havok_overlap_shape_view const *container, long key) const { return out; }
};

struct s_havok_penetration_query_input
{
	s_havok_penetration_table *dispatcher;
	c_havok_overlap_part_filter *filter;
};

class c_havok_key_block_allocator
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void release(void *block, long size, long kind) {}
};

inline void havok_key_array_free(long *data, long count)
{
	c_havok_key_block_allocator *allocator = (c_havok_key_block_allocator *)havok_get_memory_allocator();
	allocator->release(data, count * sizeof(long), k_havok_array_block_tag);
}

inline long havok_key_array_inline_capacity()
{
	return k_havok_tree_inline_key_count;
}

// Slot 12 fills the same buffer as s_havok_key_array_with_buffer in havok_tree_distance_and_cast.cpp.
// This view uses an unsigned capacity word and frees the block through havok_key_array_free.
struct s_havok_overlap_key_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[k_havok_tree_inline_key_count];

	s_havok_overlap_key_array() : data(storage), size(0), capacity_and_flags(havok_key_array_inline_capacity() | k_havok_array_unowned_flag) {}
	__forceinline ~s_havok_overlap_key_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			havok_key_array_free(data, capacity_and_flags & k_havok_array_capacity_mask);
		}
	}
};

// The first shape's bounds in the tree's frame select candidate keys. For each key that
// passes the filter, the dispatcher supplies a penetration test without creating a child agent.
// @retail 0x2ead90
void __cdecl havok_tree_query_penetrations(void const *other_body, void const *tree_body, void const *input, void *collector)
{
	HAVOK_ADD_TIMER("LtBvTree");
	s_havok_relative_bounds bounds;
	havok_noop_constructor(&bounds);
	havok_compute_relative_bounds(other_body, tree_body, input, &bounds);
	c_havok_overlap_shape_view const *tree = ((s_havok_overlap_query_side const *)tree_body)->shape;
	s_havok_overlap_key_array keys;
	tree->overlapping_keys(&bounds, &keys);
	HAVOK_ADD_TIMER("StNarrowPhase");
	long const kind_a = havok_query_side_get_shape(other_body)->kind();
	long *key = keys.data;
	long *const end = keys.data + keys.size;
	s_havok_overlap_query_side part;
	part.parent = (s_havok_overlap_query_side const *)tree_body;
	part.placement = ((s_havok_overlap_query_side const *)tree_body)->placement;
	c_havok_overlap_shape_view const *container = (c_havok_overlap_shape_view const *)((s_node const *)tree)->get_next_event();
	__declspec(align(16)) char buffer[0x100];
	while (key != end)
	{
		byte allowed;
		if (((s_flag_byte *)((s_havok_penetration_query_input const *)input)->filter->allowed(
			&allowed, input, other_body, tree_body, container, *key))->is_set())
		{
			c_havok_overlap_shape_view const *child = container->part(*key, buffer);
			part.set_part(*key, child);
			long const kind_b = child->kind();
			t_havok_penetration_query query = ((s_havok_penetration_query_input const *)input)->dispatcher->queries[kind_a][kind_b];
			query(other_body, &part, input, collector);
			byte stop;
			if (((s_flag_byte *)((c_havok_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
			{
				break;
			}
		}
		key++;
	}
	HAVOK_ADD_TIMER("lt");
}
