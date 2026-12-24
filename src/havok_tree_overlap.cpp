// @flags /Od /Ob1 /GL- /GX /GF
// Havok (third-party physics library): the unoptimised build (inline
// functions expanded, nothing else optimised) of two queries of one shape
// against a shape holding a tree of parts. The first is the same query as
// src/havok_tree_agent_contacts_and_cast.cpp: the agents are brought up to date, then each runs
// its query against its part. The second gathers the keys of the parts that
// overlap the first shape's bounds and runs the dispatcher's query for each
// part the input's filter allows. Both stop when the collector says to, and
// each phase is marked in the timing stream.
//
// Their small helpers were not expanded, and the linker folded them onto game
// functions with the same bytes, so they are called by their game names.
#include "havok_agent_queries.h"
#include "havok_timer_marks.h"
#include "havok_relative_bounds.h"
// the game's linked-node getter, whose bytes are those of the tree shape's
// container getter (src/breakable_surface_state.cpp)
#include "query_node.h"

typedef unsigned char byte;

// a one-byte truth value (src/breakable_surface_state.cpp)
struct s_flag_byte
{
	byte value;
	bool is_set() const;
	s_flag_byte *set(byte new_value);
};

// the game's flag copy, whose bytes are those of the collector's stop flag
// getter (src/havok_collector_stop_flag.cpp)
struct c_havok_collector_stop_flag
{
	byte unknown00[4];
	byte value;

	byte *copy_value(byte *output) const;
};

class c_allocator;
c_allocator *havok_get_memory_allocator(void);
void *__fastcall havok_noop_constructor(void *arg_0);

// whether the timing stream has room for another mark, as a flag built in a
// temporary (a temporary's byte sits right under the frame's saved registers,
// where retail keeps it; a named flag would sit 3 bytes lower)
struct s_havok_timer_has_room : s_flag_byte
{
	s_havok_timer_has_room()
	{
		set((char *)g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit);
	}
};

// adds a mark to the timing stream when there is room
#define TIMER_ADD_2EAB70(text) \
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
	// the shape's kind
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	// the keys of the parts that overlap the bounds
	virtual void overlapping_keys(s_havok_relative_bounds const *bounds, void *keys) const {}
	// a container's part, built in the buffer given when it must be
	virtual c_havok_overlap_shape_view const *part(long key, char *buffer) const { return 0; }
};

// one side of a query: a shape, the key of the part concerned, where it sits,
// and the side it is a part of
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

// the shape a side holds
inline c_havok_overlap_shape_view const *havok_query_side_get_shape(void const *side)
{
	return ((s_havok_overlap_query_side const *)side)->shape;
}

// runs the queries of one part of a pair
class c_havok_overlap_part_agent
{
public:
	virtual void slot_0() {}
	virtual void query(void const *a, void const *b, void const *input, void *collector) {}
};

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

// Tests a tree shape for overlap through its child agents until the collector has enough.
// @retail 0x2eab70
void c_havok_tree_penetration_query::havok_tree_agent_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	TIMER_ADD_2EAB70("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, b, input, havok_create_pair_agent);
	TIMER_ADD_2EAB70("StNarrowPhase");
	s_havok_overlap_agent_entry *entry = ((s_havok_overlap_agent_list *)this)->entries.data;
	s_havok_overlap_agent_entry *const end = ((s_havok_overlap_agent_list *)this)->entries.end();
	s_havok_overlap_query_side part;
	part.parent = (s_havok_overlap_query_side const *)b;
	part.placement = ((s_havok_overlap_query_side const *)b)->placement;
	s_node const *tree = (s_node const *)((s_havok_overlap_query_side const *)b)->shape;
	c_havok_overlap_shape_view const *container = (c_havok_overlap_shape_view const *)tree->get_next_event();
	__declspec(align(16)) char buffer[0x100];
	while (entry != end)
	{
		c_havok_overlap_shape_view const *child = container->part(entry->key, buffer);
		part.set_part(entry->key, child);
		entry->agent->query(a, &part, input, collector);
		byte stop;
		if (((s_flag_byte *)((c_havok_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
		{
			break;
		}
		entry++;
	}
	TIMER_ADD_2EAB70("lt");
}

typedef void (__cdecl *t_havok_penetration_query)(void const *a, void const *b, void const *input, void *collector);

// the queries for each pair of shape kinds
struct s_havok_penetration_table
{
	char unknown0[0x118c];
	t_havok_penetration_query queries[32][32];
};

class c_havok_overlap_part_filter
{
public:
	// whether the part of the second side may meet the first side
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
	allocator->release(data, count * sizeof(long), 0x12);
}

// how many keys are kept in place
inline long havok_key_array_inline_capacity()
{
	return 0x80;
}

// up to 128 keys kept in place, more in a block from the allocator
struct s_havok_overlap_key_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[0x80];

	s_havok_overlap_key_array() : data(storage), size(0), capacity_and_flags(havok_key_array_inline_capacity() | 0x80000000) {}
	__forceinline ~s_havok_overlap_key_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			havok_key_array_free(data, capacity_and_flags & 0x7fffffff);
		}
	}
};

// Tests a tree shape for overlap with another shape without a kept agent.
// @retail 0x2ead90
void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	TIMER_ADD_2EAB70("LtBvTree");
	s_havok_relative_bounds bounds;
	havok_noop_constructor(&bounds);
	havok_compute_relative_bounds(a, b, input, &bounds);
	c_havok_overlap_shape_view const *tree = ((s_havok_overlap_query_side const *)b)->shape;
	s_havok_overlap_key_array keys;
	tree->overlapping_keys(&bounds, &keys);
	TIMER_ADD_2EAB70("StNarrowPhase");
	long const kind_a = havok_query_side_get_shape(a)->kind();
	long *key = keys.data;
	long *const end = keys.data + keys.size;
	s_havok_overlap_query_side part;
	part.parent = (s_havok_overlap_query_side const *)b;
	part.placement = ((s_havok_overlap_query_side const *)b)->placement;
	c_havok_overlap_shape_view const *container = (c_havok_overlap_shape_view const *)((s_node const *)tree)->get_next_event();
	__declspec(align(16)) char buffer[0x100];
	while (key != end)
	{
		byte allowed;
		if (((s_flag_byte *)((s_havok_penetration_query_input const *)input)->filter->allowed(&allowed, input, a, b, container, *key))->is_set())
		{
			c_havok_overlap_shape_view const *child = container->part(*key, buffer);
			part.set_part(*key, child);
			long const kind_b = child->kind();
			t_havok_penetration_query query = ((s_havok_penetration_query_input const *)input)->dispatcher->queries[kind_a][kind_b];
			query(a, &part, input, collector);
			byte stop;
			if (((s_flag_byte *)((c_havok_collector_stop_flag const *)collector)->copy_value(&stop))->is_set())
			{
				break;
			}
		}
		key++;
	}
	TIMER_ADD_2EAB70("lt");
}
