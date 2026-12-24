// @flags /O2 /GL- /GX
// Havok (third-party physics library): pairs that begin and end, passed to
// the world's dispatcher while an object collects what it hands back: its
// list of 16-byte entries is copied through as the dispatcher goes, into a
// stack array that then becomes the new list.
#include "havok_stack_arrays.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"

// orders each pair by the second words of its two objects, then the pairs
void __cdecl havok_broadphase_prepare_pair_list(s_havok_stack_pair_entry *pairs, long count);

class c_havok_pair_filter_interface
{
public:
	virtual void slot_0() {}
};

// a reference-counted object that is told of the pairs through its second
// base
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

// what the dispatcher hands the pairs to while it runs
struct s_havok_pair_callback_interface
{
	void const *table;
};

class c_havok_overlap_dispatcher
{
public:
	char unknown0[0x24];
	s_havok_pair_callback_interface *handler;
	char unknown28[0x100 - 0x28];
	// the dispatcher's own handler, put back when a caller is done
	s_havok_pair_callback_interface own_handler;

	void set_handler(s_havok_pair_callback_interface *value) { handler = value; }
	void havok_broadphase_dispatch_pair_changes(s_havok_stack_pair_entry const *added, long added_count, s_havok_stack_pair_entry const *removed,
		long removed_count, c_havok_pair_filter_interface *listener);
};

// the world's collision tolerance
struct s_havok_broad_phase_tolerance
{
	long field_0;
	long field_4;
	float distance;
};

struct s_havok_broad_phase_world
{
	char unknown0[0xcc];
	s_havok_broad_phase_tolerance *tolerance;
	c_havok_referenced_pair_filter *pair_listener;
	char unknownd4[0x138 - 0xd4];
	c_havok_overlap_dispatcher *dispatcher;
	char unknown13c[0x238 - 0x13c];
	long pair_capacity;

	s_havok_broad_phase_tolerance *get_tolerance() const { return tolerance; }
};

// one entry of the object's list
struct s_havok_island_cache_entry
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_island_overlap_array
{
	s_havok_island_cache_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_island_cache_entry *begin() const { return data; }
	s_havok_island_cache_entry *finish() const { return data + size; }
};

struct s_havok_sweep_island_member;
class c_havok_broad_phase_sweep;

// what comes before the handler part of the object
struct s_havok_pair_collector_prefix
{
	char unknown0[0x1c];
};

class c_havok_island_pair_collector : public s_havok_pair_collector_prefix, public s_havok_pair_callback_interface
{
public:
	s_havok_broad_phase_world *world;
	char unknown24[0x30 - 0x24];
	bool examined;
	char unknown31[0x3c - 0x31];
	s_havok_sweep_island_member **members;
	long member_count;
	char unknown44[0x68 - 0x44];
	s_havok_island_overlap_array entries;
	s_havok_stack_pair_entry *pending;
	long pending_count;
	char unknown7c[0x98 - 0x7c];
	s_havok_broad_phase_tolerance *tolerance;
	// the entries still to be read, their end, and where the next one kept
	// is written, while the dispatcher runs
	s_havok_island_cache_entry *read;
	s_havok_island_cache_entry *end;
	s_havok_island_cache_entry *write;

	void havok_island_update_pairs(s_havok_stack_pair_entry *added, long added_count, s_havok_stack_pair_entry *removed, long removed_count);
};

// the same object as the island's narrow phase knows it
class c_havok_island_narrow_phase : public c_havok_island_pair_collector
{
public:
	void havok_broad_phase_sweep_island(void const *step, void const *input);
};

// sets the entries from a number of others; the room is already there
inline void havok_island_replace_pair_records(s_havok_island_overlap_array &entries, s_havok_stack_vector_buffer const &from)
{
	s_havok_island_cache_entry *destination = entries.data;
	long const count = from.size;
	entries.size = count;
	s_havok_island_cache_entry const *source = (s_havok_island_cache_entry const *)from.data;
	for (long i = 0; i < count; i++)
	{
		destination[i] = source[i];
	}
}

// Sorts the pairs that began and ended and merges them into the pair list of the island.
// @retail 0x3173f0
void c_havok_island_pair_collector::havok_island_update_pairs(s_havok_stack_pair_entry *added, long added_count, s_havok_stack_pair_entry *removed, long removed_count)
{
	if (added_count == 0 && removed_count == 0)
	{
		return;
	}
	havok_broadphase_prepare_pair_list(added, added_count);
	havok_broadphase_prepare_pair_list(removed, removed_count);
	long const capacity = entries.size + added_count;
	s_havok_stack_vector_buffer kept(capacity);
	read = entries.begin();
	end = entries.finish();
	write = (s_havok_island_cache_entry *)kept.data;
	tolerance = world->get_tolerance();
	world->dispatcher->set_handler(this);
	c_havok_pair_filter_interface *listener = world->pair_listener;
	c_havok_overlap_dispatcher *const dispatcher = world->dispatcher;
	dispatcher->havok_broadphase_dispatch_pair_changes(added, added_count, removed, removed_count, listener);
	world->dispatcher->handler = &world->dispatcher->own_handler;
	while (read < end)
	{
		*write = *read;
		write++;
		read++;
	}
	kept.size = write - (s_havok_island_cache_entry *)kept.data;
	if ((long)(entries.capacity_and_flags & 0x7fffffff) < kept.size)
	{
		if ((entries.capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_island_cache_entry *const block = entries.data;
			g_havok_block_allocator->release_block(block, (0x7fffffff & entries.capacity_and_flags) * sizeof(s_havok_island_cache_entry), 0x12);
		}
		entries.data = (s_havok_island_cache_entry *)g_havok_block_allocator->allocate_block(kept.size * sizeof(s_havok_island_cache_entry), 0x12);
		entries.capacity_and_flags = kept.size;
	}
	havok_island_replace_pair_records(entries, kept);
}

__forceinline void havok_broad_phase_add_timer(char const *label)
{
	bool const room = g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit;
	if (room)
		havok_timer_append_unchecked(label);
}

// a box around a member's shape
struct s_havok_axis_sweep_box
{
	float minimum[4];
	float maximum[4];
};

struct s_havok_sweep_body_motion
{
	char unknown0[0x20];
	char transform[0x40];
};

class c_havok_broad_phase_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void get_bounds(void const *transform, float tolerance, s_havok_axis_sweep_box *bounds) {}
};

struct s_havok_sweep_shape_motion
{
	c_havok_broad_phase_shape *shape;
	long field_4;
	s_havok_sweep_body_motion const *motion;
	long field_c;
};

// what the broad phase knows a member by
struct s_havok_broad_phase_key
{
	long field_0;
};

struct s_havok_sweep_collidable : s_havok_sweep_shape_motion, s_havok_broad_phase_key
{
};

struct s_havok_sweep_island_member
{
	char unknown0[0xc];
	s_havok_sweep_collidable collidable;
};

// the broad phase: its sixth slot sweeps the members' boxes, giving the pairs
// that begin and end
class c_havok_broad_phase_sweep
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void sweep(s_havok_broad_phase_key **handles, s_havok_axis_sweep_box *bounds, long count, s_havok_stack_pair_array *added, s_havok_stack_pair_array *removed) {}
};

// the broad phase over the members (the first argument is the broad phase;
// the second is not used): each member's box, grown by half the
// world's tolerance, swept for the pairs that begin and end, the pairs kept
// waiting added to those that begin, all passed on to be dispatched
// @retail 0x3175e0
void c_havok_island_narrow_phase::havok_broad_phase_sweep_island(void const *step, void const *input)
{
	c_havok_broad_phase_sweep *sweep = (c_havok_broad_phase_sweep *)step;
	havok_broad_phase_add_timer("LtBroadPhase");
	s_havok_stack_pair_array added(world->pair_capacity);
	s_havok_stack_pair_array removed(world->pair_capacity);
	long const count = member_count;
	long const extent_bytes = (count * sizeof(s_havok_axis_sweep_box) + 15) & ~15;
	s_havok_axis_sweep_box *bounds = (s_havok_axis_sweep_box *)havok_stack_array_allocate(extent_bytes);
	long const handles_size = (count * sizeof(s_havok_broad_phase_key *) + 15) & ~15;
	s_havok_broad_phase_key **handles = (s_havok_broad_phase_key **)havok_stack_array_allocate(handles_size);
	s_havok_broad_phase_tolerance const *world_tolerance = world->tolerance;
	float const tolerance = world_tolerance->distance * 0.5f;
	havok_broad_phase_add_timer("StCalcAabbs");
	{
		s_havok_axis_sweep_box *box = bounds;
		s_havok_sweep_island_member **member = members;
		s_havok_broad_phase_key **handle = handles;
		for (int i = member_count - 1; i >= 0; i--)
		{
			s_havok_sweep_collidable *collidable = &(*member)->collidable;
			*handle = collidable;
			collidable->shape->get_bounds(collidable->motion->transform, tolerance, box);
			box++;
			member++;
			handle++;
		}
	}
	havok_broad_phase_add_timer("St3AxisSweep");
	long const sweep_count = member_count;
	sweep->sweep(handles, bounds, sweep_count, &added, &removed);
	havok_broad_phase_add_timer("StExamine");
	long const pending_size = pending_count;
	if (pending_size > 0)
	{
		long const old = added.size;
		long const size = old + pending_size;
		long capacity = added.capacity_and_flags & 0x7fffffff;
		if (capacity < size)
		{
			capacity *= 2;
			havok_array_set_capacity(&added, size >= capacity ? size : capacity, sizeof(s_havok_stack_pair_entry));
		}
		added.size = size;
		for (int j = 0; j < pending_count; j++)
		{
			added.data[old + j] = pending[j];
		}
		pending_count = 0;
	}
	g_havok_block_allocator->release_stack(handles, handles_size);
	g_havok_block_allocator->release_stack(bounds, extent_bytes);
	havok_island_update_pairs(added.data, added.size, removed.data, removed.size);
	examined = true;
	havok_broad_phase_add_timer("lt");
}
