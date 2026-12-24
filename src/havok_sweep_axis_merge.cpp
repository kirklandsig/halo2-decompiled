// @flags /O2 /GL-
// Havok (third-party physics library): merges two sorted runs of one axis's
// interval endpoints back into place, telling each object where its
// endpoints now sit.
#include "havok_referenced_objects.h"

// an array of longs whose storage comes from the allocator's stack area
// (src/havok_axis_sweep.cpp)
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

struct s_havok_stack_long_array : s_havok_long_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_stack_long_array(long capacity);
	~s_havok_stack_long_array();
};

// one end of an object's interval on an axis: its position, whose low bit
// says whether it is the upper end, and the object's index
struct s_havok_axis_endpoint
{
	unsigned short value;
	unsigned short object;
};

// where each axis's lower and upper endpoint index sits in an object's
// 16-byte record, in bytes
static const long g_havok_sweep_endpoint_offsets[6] = {8, 10, 0, 4, 2, 6};

// the endpoint at out, recorded in its object as sitting at its index
inline void havok_sweep_record_endpoint_slot(s_havok_axis_endpoint const *out, s_havok_axis_endpoint const *endpoints, char *objects, long axis)
{
	long const index = out - endpoints;
	long const offset = g_havok_sweep_endpoint_offsets[axis * 2 + (out->value & 1)];
	*(unsigned short *)(objects + out->object * 16 + offset) = (unsigned short)index;
}

// the indices of the endpoints to remove
struct s_havok_removed_slots
{
	unsigned short *indices;
	long count;
};

// each object's new index, by its old one
struct s_havok_box_renumbering
{
	unsigned short *new_index;
};

void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size);
// the order the sort compares by, an empty object passed by value
struct s_havok_slot_order
{
};

void __cdecl havok_sweep_sort_slots(unsigned short *entries, int low, int high, s_havok_slot_order order);

class c_havok_sweep_axis_editor
{
public:
	s_havok_axis_endpoint *endpoints;
	long size;
	unsigned long capacity_and_flags;

	void havok_sweep_axis_merge_runs(char *objects, long first_count, long second_count, long axis);
	void havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering);
};

// the first run (after the sentinel at the start) is copied aside, then the
// two runs are merged into the list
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

// the endpoints at the removed indices taken out, the rest moved down, each
// renumbered to its object's new index, and the objects told where their
// endpoints now sit
// @retail 0x2e2370
void c_havok_sweep_axis_editor::havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering)
{
	s_havok_slot_order order = {};
	if (removed->count > 1)
	{
		havok_sweep_sort_slots(removed->indices, 0, removed->count - 1, order);
	}
	long const removed_count = removed->count;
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
