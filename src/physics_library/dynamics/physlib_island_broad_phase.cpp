// @flags /O2 /GL- /GX
// The broad phase finds pairs of bodies whose bounding boxes overlap.
// An island groups bodies that the simulation advances together.
// Start at physlib_broad_phase_sweep_island, at the end. It collects overlaps that begin or end.
// physlib_island_update_pairs, above it, uses these two lists of 8-byte pairs to rebuild the island's
// 16-byte overlap records.
#include "physlib_stack_arrays.h"
#include "physlib_timer_marks.h"
#include "physlib_growable_array.h"
#include "physlib_overlap_dispatcher.h"

// Put the endpoint with the smaller object ID first in each pair, then sort the pairs by both IDs.
// The dispatcher needs both orders to merge the lists.
void __cdecl physlib_broadphase_prepare_pair_list(s_physlib_overlap_pair *pairs, long count);

// The start of the world's collision input, s_physlib_collision_input_fields in physlib_world.h.
// The sweep reads only the contact margin. physlib_island_add_pair uses the same record to create the
// collision agents of new pairs.
struct s_physlib_broad_phase_collision_input
{
	long dispatcher;
	long filter;
	float contact_margin; // World units.
};

// This view of c_physlib_world names what the broad phase reads.
struct s_physlib_broad_phase_world
{
	char unknown0[0xcc];
	s_physlib_broad_phase_collision_input *collision_input;
	c_physlib_referenced_pair_filter *collision_filter;
	char unknownd4[0x138 - 0xd4];
	c_physlib_overlap_dispatcher *dispatcher; // c_physlib_world calls it pair_dispatch_table.
	char unknown13c[0x238 - 0x13c];
	long update_pair_capacity; // Initial room for pairs in each of the sweep's two lists.

	s_physlib_broad_phase_collision_input *get_collision_input() const { return collision_input; }
};

// This view of s_physlib_island_agent_entry in physlib_simulation_island.h records an overlapping pair.
// first and second point to the bodies' broad phase handles. When the world enables the contact time
// search, search_step sets the initial test tolerance for pairs with an agent. A failed test starts
// the search one step higher. A negative value skips the search.
struct s_physlib_island_cache_entry
{
	long first;
	long second;
	long agent;
	long search_step;
};

struct s_physlib_island_overlap_array
{
	s_physlib_island_cache_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_island_cache_entry *begin() const { return data; }
	s_physlib_island_cache_entry *finish() const { return data + size; }
};

struct s_physlib_sweep_island_member;
class c_physlib_broad_phase_sweep;

// The island's solver totals, which come before its pair listener.
struct s_physlib_pair_collector_prefix
{
	char unknown0[0x1c];
};

// This view of c_physlib_simulation_island names what the broad phase uses. Its second base is the listener
// that receives the changes the dispatcher reports for pairs of two bodies.
class c_physlib_island_pair_collector : public s_physlib_pair_collector_prefix, public s_physlib_pair_callback_interface
{
public:
	s_physlib_broad_phase_world *world;
	char unknown24[0x30 - 0x24];
	bool can_add_pairs_directly;
	char unknown31[0x3c - 0x31];
	s_physlib_sweep_island_member **members;
	long member_count;
	char unknown44[0x68 - 0x44];
	s_physlib_island_overlap_array entries; // The overlap records that c_physlib_simulation_island calls agents.
	s_physlib_overlap_pair *deferred_pairs; // Pairs that other islands queued for this island's next sweep.
	long deferred_pair_count;
	char unknown7c[0x98 - 0x7c];
	s_physlib_broad_phase_collision_input *collision_input;
	// During dispatch, next and end delimit the unprocessed records. written advances through the
	// stack buffer.
	s_physlib_island_cache_entry *next;
	s_physlib_island_cache_entry *end;
	s_physlib_island_cache_entry *written;

	void physlib_island_update_pairs(s_physlib_overlap_pair *added, long added_count, s_physlib_overlap_pair *removed, long removed_count);
};

// This view of c_physlib_island_collision_detection in physlib_island_step.h has the pair collector as its base to
// match the original's code.
#define c_physlib_island_broad_phase_view c_physlib_island_collision_detection
class c_physlib_island_broad_phase_view : public c_physlib_island_pair_collector
{
public:
	void physlib_broad_phase_sweep_island(void const *broadphase, void const *input);
};
CHECK_OFFSET(c_physlib_island_broad_phase_view, entries, 0x68);
#undef c_physlib_island_broad_phase_view

// Replace the island's overlap records with the stack buffer's records and set the new count.
// Each vector holds one 16-byte overlap record.
// The caller must reserve enough space for all retained records before the copy.
inline void physlib_island_replace_pair_records(s_physlib_island_overlap_array &entries, s_physlib_stack_vector_buffer const &from)
{
	s_physlib_island_cache_entry *destination = entries.data;
	long const count = from.size;
	entries.size = count;
	s_physlib_island_cache_entry const *source = (s_physlib_island_cache_entry const *)from.data;
	for (long i = 0; i < count; i++)
	{
		destination[i] = source[i];
	}
}

// Rebuilds the island's overlap records from the lists of added and removed pairs.
// Both lists are sorted in place. The dispatcher skips pairs present in both and filters new pairs.
// The island's callbacks merge the changes into a stack buffer, followed by the untouched tail of the old list.
// They advance next and written: physlib_island_add_pair in physlib_overlap_pair_merge.cpp for a new pair, which
// calls the two pointers cursor and out, and physlib_island_remove_pair in physlib_pair_cache_removal.cpp for an
// ended one.
// @retail 0x3173f0
void c_physlib_island_pair_collector::physlib_island_update_pairs(s_physlib_overlap_pair *added, long added_count, s_physlib_overlap_pair *removed, long removed_count)
{
	if (added_count == 0 && removed_count == 0)
	{
		return;
	}
	physlib_broadphase_prepare_pair_list(added, added_count);
	physlib_broadphase_prepare_pair_list(removed, removed_count);
	long const capacity = entries.size + added_count;
	s_physlib_stack_vector_buffer merged(capacity);
	next = entries.begin();
	end = entries.finish();
	written = (s_physlib_island_cache_entry *)merged.data;
	collision_input = world->get_collision_input();
	// The island listens for pairs of two bodies until the dispatch ends.
	world->dispatcher->set_body_pair_listener(this);
	c_physlib_pair_filter_interface *collision_filter = world->collision_filter;
	c_physlib_overlap_dispatcher *const dispatcher = world->dispatcher;
	dispatcher->physlib_broadphase_dispatch_pair_changes(added, added_count, removed, removed_count, collision_filter);
	world->dispatcher->body_pair_listener = &world->dispatcher->default_listener;

	// The callbacks stop at the last changed pair. Later records carry over unchanged.
	while (next < end)
	{
		*written = *next;
		written++;
		next++;
	}
	merged.size = written - (s_physlib_island_cache_entry *)merged.data;

	// The temporary list now holds the complete set of overlaps. The island's array gets a new block if it is too small.
	if ((long)(entries.capacity_and_flags & k_physlib_array_capacity_mask) < merged.size)
	{
		if ((entries.capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_island_cache_entry *const block = entries.data;
			g_physlib_block_allocator->release_block(block,
				(k_physlib_array_capacity_mask & entries.capacity_and_flags) * sizeof(s_physlib_island_cache_entry),
				k_physlib_array_block_tag);
		}
		entries.data = (s_physlib_island_cache_entry *)g_physlib_block_allocator->allocate_block(
			merged.size * sizeof(s_physlib_island_cache_entry), k_physlib_array_block_tag);
		entries.capacity_and_flags = merged.size;
	}
	physlib_island_replace_pair_records(entries, merged);
}

// Records a timing mark if the buffer has room. physlib_timer_marks.h explains the labels.
__forceinline void physlib_broad_phase_add_timer(char const *label)
{
	bool const room = g_physlib_timing_buffer_cursor < g_physlib_timing_buffer_limit;
	if (room)
		physlib_timer_append_unchecked(label);
}

// A bounding box along the axes of the world.
struct s_physlib_axis_sweep_box
{
	float minimum[4];
	float maximum[4];
};

struct s_physlib_sweep_body_motion
{
	char unknown0[0x20];
	char transform[0x40];
};

// Only get_bounds is called through this view of c_shape_query_base.
class c_physlib_broad_phase_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_axis_sweep_box *bounds) {}
};

// The head of a collidable, the part of a body that links its shape to its placement.
struct s_physlib_sweep_shape_motion
{
	c_physlib_broad_phase_shape *shape;
	long key;
	s_physlib_sweep_body_motion const *motion;
	long parent;
};

// The broad phase uses this part of the collidable as its handle.
struct s_physlib_broad_phase_key
{
	long sweep_box_index;
};

struct s_physlib_sweep_collidable : s_physlib_sweep_shape_motion, s_physlib_broad_phase_key
{
};

struct s_physlib_sweep_island_member
{
	char unknown0[0xc];
	s_physlib_sweep_collidable collidable;
};

// The start of the broad phase's virtual table. The sixth slot, sweep, is physlib_sweep_move_boxes in
// c_physlib_axis_sweep. It takes the boxes to their new places and reports overlaps that start or end.
class c_physlib_broad_phase_sweep
{
public:
	virtual void destructor_slot() {}
	virtual void add_box_slot() {}
	virtual void insert_boxes_slot() {}
	virtual void remove_box_slot() {}
	virtual void remove_boxes_slot() {}
	virtual void sweep(s_physlib_broad_phase_key **handles, s_physlib_axis_sweep_box *bounds, long count, s_physlib_stack_pair_array *added, s_physlib_stack_pair_array *removed) {}
};

// Sweeps the island's bounding boxes and updates its overlap records.
// Each shape receives half the world's contact margin as its bounds tolerance. Pairs that other islands queued
// for this one join the new overlaps before dispatch. The input argument is unused.
// @retail 0x3175e0
void c_physlib_island_collision_detection::physlib_broad_phase_sweep_island(void const *broadphase, void const *input)
{
	// The world passes the sweep object through an untyped pointer.
	c_physlib_broad_phase_sweep *sweep = (c_physlib_broad_phase_sweep *)broadphase;
	physlib_broad_phase_add_timer("LtBroadPhase");
	s_physlib_stack_pair_array added(world->update_pair_capacity);
	s_physlib_stack_pair_array removed(world->update_pair_capacity);
	long const count = member_count;
	long const bounds_bytes = (count * sizeof(s_physlib_axis_sweep_box) + k_physlib_stack_alignment_mask)
		& ~k_physlib_stack_alignment_mask;
	s_physlib_axis_sweep_box *bounds = (s_physlib_axis_sweep_box *)physlib_stack_array_allocate(bounds_bytes);
	long const handles_bytes = (count * sizeof(s_physlib_broad_phase_key *) + k_physlib_stack_alignment_mask)
		& ~k_physlib_stack_alignment_mask;
	s_physlib_broad_phase_key **handles = (s_physlib_broad_phase_key **)physlib_stack_array_allocate(handles_bytes);
	s_physlib_broad_phase_collision_input const *world_collision_input = world->collision_input;
	float const bounds_tolerance = world_collision_input->contact_margin * 0.5f;
	// Collect broad-phase handles and compute each member's expanded bounding box.
	physlib_broad_phase_add_timer("StCalcAabbs");
	{
		s_physlib_axis_sweep_box *box = bounds;
		s_physlib_sweep_island_member **member = members;
		s_physlib_broad_phase_key **handle = handles;
		for (int i = member_count - 1; i >= 0; i--)
		{
			s_physlib_sweep_collidable *collidable = &(*member)->collidable;
			*handle = collidable;
			collidable->shape->get_bounds(collidable->motion->transform, bounds_tolerance, box);
			box++;
			member++;
			handle++;
		}
	}
	// Sweep the updated boxes to find overlaps that started or ended.
	physlib_broad_phase_add_timer("St3AxisSweep");
	long const sweep_count = member_count;
	sweep->sweep(handles, bounds, sweep_count, &added, &removed);
	// Fold previously queued pairs into the new-overlap list before dispatch.
	physlib_broad_phase_add_timer("StExamine");
	long const queued_count = deferred_pair_count;
	if (queued_count > 0)
	{
		long const previous_added_count = added.size;
		long const size = previous_added_count + queued_count;
		long capacity = added.capacity_and_flags & k_physlib_array_capacity_mask;
		if (capacity < size)
		{
			capacity *= 2;
			physlib_array_set_capacity(&added, size >= capacity ? size : capacity, sizeof(s_physlib_overlap_pair));
		}
		added.size = size;
		for (int j = 0; j < deferred_pair_count; j++)
		{
			added.data[previous_added_count + j] = deferred_pairs[j];
		}
		deferred_pair_count = 0;
	}
	// Free the sweep scratch buffers and update the island's overlap records.
	g_physlib_block_allocator->release_stack(handles, handles_bytes);
	g_physlib_block_allocator->release_stack(bounds, bounds_bytes);
	physlib_island_update_pairs(added.data, added.size, removed.data, removed.size);
	// Other islands can now add overlaps with this island directly until it integrates or wakes again.
	can_add_pairs_directly = true;
	physlib_broad_phase_add_timer("lt");
}
