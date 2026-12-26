// @flags /O2 /GL-
// Batch changes move endpoints in the sorted list for one sweep axis. Each box records
// the new positions of its endpoints so later queries can find them directly.

#include "havok_referenced_objects.h"
#include "havok_growable_array.h"
#include "havok_sweep_origin_shift.h"

struct s_havok_long_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_long_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_long_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

// The temporary copy of the first run uses the allocator's stack storage.
struct s_havok_stack_long_array : s_havok_long_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_stack_long_array(long capacity);
	~s_havok_stack_long_array();
};

// The low bit of the position marks an upper endpoint.
struct s_havok_axis_endpoint
{
	unsigned short value;
	unsigned short object;
};

// Byte offsets of the lower and upper slots for x, y and z, in that order.
// The box stores its six slots in the order lower y, lower z, upper y, upper z, lower x, upper x.
static const long g_havok_sweep_endpoint_offsets[6] = {8, 10, 0, 4, 2, 6};

inline void havok_sweep_record_endpoint_slot(s_havok_axis_endpoint const *out, s_havok_axis_endpoint const *endpoints, char *objects, long axis)
{
	long const index = out - endpoints;
	long const offset = g_havok_sweep_endpoint_offsets[axis * 2 + (out->value & 1)];
	*(unsigned short *)(objects + out->object * 16 + offset) = (unsigned short)index;
}

struct s_havok_removed_slots
{
	unsigned short *indices;
	long count;
};

// The old box index selects the new index after compaction.
struct s_havok_box_renumbering
{
	unsigned short *new_index;
};

struct s_havok_slot_order
{
};

class c_havok_sweep_axis_editor
{
public:
	s_havok_axis_endpoint *endpoints;
	long size;
	unsigned long capacity_and_flags;

	void havok_sweep_axis_merge_runs(char *objects, long first_count, long second_count, long axis);
	void havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering);
};

// Copy the old run aside so the merge can overwrite it. Leave the leading sentinel
// and any entries before the first new endpoint in place. New endpoints come first on ties.
// @retail 0x2e2190
void c_havok_sweep_axis_editor::havok_sweep_axis_merge_runs(char *objects, long first_count, long second_count, long axis)
{
	s_havok_stack_long_array first_copy(first_count);
	first_copy.size = first_count;
	for (long index = 0; index < first_count; index++)
	{
		first_copy.data[index] = ((long *)endpoints)[index];
	}
	s_havok_axis_endpoint const *first = (s_havok_axis_endpoint const *)first_copy.data + 1;
	s_havok_axis_endpoint const *second = endpoints + first_count;
	s_havok_axis_endpoint *out = endpoints + 1;
	s_havok_axis_endpoint const *first_end = (s_havok_axis_endpoint const *)first_copy.data + first_count;
	s_havok_axis_endpoint const *second_end = endpoints + first_count + second_count;
	while (first->value < second->value)
	{
		first++;
		out++;
	}
	while (first < first_end)
	{
		if (second >= second_end)
		{
			while (first < first_end)
			{
				*out = *first;
				havok_sweep_record_endpoint_slot(out, endpoints, objects, axis);
				first++;
				out++;
			}
			break;
		}
		while (first->value < second->value && first < first_end)
		{
			*out = *first;
			havok_sweep_record_endpoint_slot(out, endpoints, objects, axis);
			first++;
			out++;
		}
		while (first->value >= second->value && second < second_end)
		{
			*out = *second;
			havok_sweep_record_endpoint_slot(out, endpoints, objects, axis);
			second++;
			out++;
		}
	}
	while (second < second_end)
	{
		*out = *second;
		havok_sweep_record_endpoint_slot(out, endpoints, objects, axis);
		second++;
		out++;
	}
}

// Sort the slots to remove and close the gaps in one pass. Even endpoints before the
// first gap need new box indices because the boxes have already moved.
// @retail 0x2e2370
void c_havok_sweep_axis_editor::havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering)
{
	s_havok_slot_order order = {};
	if (removed->count > 1)
	{
		havok_sweep_sort_slots(removed->indices, 0, removed->count - 1, order);
	}
	long const removed_count = removed->count;
	// The first removed slot is the first destination for a surviving endpoint.
	long out = removed->indices[0];
	long const count = size;
	long next = 1;
	long index;
	for (index = 1; index < out; index++)
	{
		unsigned short *object = &endpoints[index].object;
		*object = renumbering->new_index[*object];
	}
	while (index < count)
	{
		long end;
		if (next < removed_count)
		{
			end = removed->indices[next];
			next++;
		}
		else
		{
			end = count;
		}
		for (index++; index < end; index++, out++)
		{
			endpoints[out] = endpoints[index];
			s_havok_axis_endpoint *endpoint = &endpoints[out];
			endpoint->object = renumbering->new_index[endpoint->object];
			long const offset = g_havok_sweep_endpoint_offsets[axis * 2 + (endpoint->value & 1)];
			*(unsigned short *)(objects + endpoint->object * 16 + offset) = (unsigned short)out;
		}
	}
	long capacity = capacity_and_flags & 0x7fffffff;
	if (capacity < out)
	{
		capacity *= 2;
		havok_array_set_capacity(this, out >= capacity ? out : capacity, sizeof(s_havok_axis_endpoint));
	}
	size = out;
}
