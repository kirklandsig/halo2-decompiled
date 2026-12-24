#ifndef HAVOK_SWEEP_SEARCH_H
#define HAVOK_SWEEP_SEARCH_H
// Havok (third-party physics library): the three-axis sweep's search for the
// boxes a box overlaps, shared inline by the search that reports pairs
// (src/havok_sweep_queries.cpp) and the one that collects the boxes
// (src/unknown_2e3370.cpp).
#include "havok_sweep_quantization.h"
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

// a block from the top of the allocator's stack area, or from its overflow
// slot when the area is too small
__forceinline void *havok_sweep_allocate_query_bits(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long const free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

// what the search does with each box it finds
enum
{
	SEARCH_REPORT_PAIRS_2E1090,
	SEARCH_COLLECT_BOXES_2E1090
};

// of the boxes whose bits are set, each (not a grid cell's) that overlaps `range`
// on y and z: as a pair with `first_owner` appended to `pairs`, or its address
// appended to `found`
__forceinline void havok_sweep_collect_overlaps(c_havok_axis_sweep *sweep, long *first_owner, long *bits, s_havok_sweep_box const &range,
	s_havok_pairs *pairs, s_havok_long_array *found, int mode)
{
	s_havok_sweep_overlap_pair pair;
	pair.first = first_owner;
	s_havok_sweep_box *group = sweep->elements.data;
	long *word = bits;
	long *end = bits + (sweep->elements.size >> 5) + 1;
	for (; word < end; group += 32, word++)
	{
		unsigned long found_bits = *word;
		if (found_bits == 0)
		{
			continue;
		}
		s_havok_sweep_box *other = group;
		do
		{
			if (found_bits & 0xf)
			{
// Test one candidate for overlap and append the pair or the matching entry.
#define SEARCH_TEST_2E1090(k) \
				if (found_bits & (1 << k)) \
				{ \
					unsigned long apart; \
					havok_sweep_has_yz_gap(other[k], range, apart); \
					if (!apart && (other[k].owner & 1) == 0) \
					{ \
						if (mode == SEARCH_REPORT_PAIRS_2E1090) \
						{ \
							pair.second = other[k].owner; \
							pairs->append(pair); \
						} \
						else \
						{ \
							found->data[found->size] = (long)&other[k]; \
							found->size++; \
						} \
					} \
				}
				SEARCH_TEST_2E1090(0)
				SEARCH_TEST_2E1090(1)
				SEARCH_TEST_2E1090(2)
				SEARCH_TEST_2E1090(3)
#undef SEARCH_TEST_2E1090
			}
			other += 4;
			found_bits >>= 4;
		} while (found_bits);
	}
}

// every box (not a grid cell's) the bounds overlap: as a pair with
// `first_owner` appended to `pairs`, or its address appended to `found`
__forceinline void havok_sweep_find_overlap_pairs(c_havok_axis_sweep *sweep, s_havok_sweep_bounds const &bounds, long *first_owner,
	s_havok_pairs *pairs, s_havok_long_array *found, int mode)
{
	int const count = sweep->elements.size;
	int const words = (count >> 5) + 4;
	long *bits = (long *)havok_sweep_allocate_query_bits((words * sizeof(long) + 15) & ~15);
	havok_sweep_clear_flag_blocks(bits, count >> 3);
	s_havok_bounds16 box;
	havok_sweep_quantize_box(sweep, bounds, box);

	// one bit per box: set for the boxes whose x interval overlaps
	{
		s_havok_sweep_endpoint *endpoint = sweep->axes[0].data + 1;
		if (sweep->cells_used)
		{
			// start from the grid cell's box: the boxes it holds, less those
			// that start inside it
			int const low_x = box.low[0];
			int const slot = low_x >> (16 - sweep->cell_shift);
			if (slot > 0)
			{
				s_havok_sweep_grid_cell *cell = &sweep->cells[slot - 1];
				havok_sweep_toggle_box_bit(bits, cell->box);
				unsigned short *held = cell->boxes.data;
				for (int remaining = cell->boxes.size - 1; remaining >= 0; remaining--)
				{
					havok_sweep_toggle_box_bit(bits, *held);
					held++;
				}
				s_havok_sweep_box &cell_box = sweep->elements.data[cell->box];
				endpoint = sweep->axes[0].data + cell_box.slots[4] + 1;
				{
					s_havok_sweep_endpoint *end = sweep->axes[0].data + cell_box.slots[5];
					while (endpoint < end)
					{
						if ((endpoint->value & 1) == 0)
						{
							havok_sweep_clear_box_bit(bits, endpoint->id);
						}
						endpoint++;
					}
				}
				endpoint = sweep->axes[0].data + cell_box.slots[4] + 1;
			}
		}
		while (endpoint->value < box.low[0])
		{
			havok_sweep_toggle_box_bit(bits, endpoint->id);
			endpoint++;
		}
		while (endpoint->value < box.high[0])
		{
			if ((endpoint->value & 1) == 0)
			{
				havok_sweep_toggle_box_bit(bits, endpoint->id);
			}
			endpoint++;
		}
	}

	// where the bounds' y and z ends would sit
	s_havok_sweep_box range;
	{
		s_havok_sweep_axis &axis = sweep->axes[1];
		s_havok_sweep_endpoint *base = axis.data;
		s_havok_sweep_sort_entry *last = (s_havok_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[0] = (unsigned short)((s_havok_sweep_endpoint *)((c_havok_sweep_endpoint_search *)&axis)->first_not_below(
			(s_havok_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[1]) - base);
		range.slots[2] = (unsigned short)((s_havok_sweep_endpoint *)((c_havok_sweep_endpoint_search *)&axis)->first_not_below(
			(s_havok_sweep_sort_entry *)(base + 1), last, (unsigned short)box.high[1]) - (base + 1));
	}
	{
		s_havok_sweep_axis &axis = sweep->axes[2];
		s_havok_sweep_endpoint *base = axis.data;
		s_havok_sweep_sort_entry *last = (s_havok_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[1] = (unsigned short)((s_havok_sweep_endpoint *)((c_havok_sweep_endpoint_search *)&axis)->first_not_below(
			(s_havok_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[2]) - base);
		range.slots[3] = (unsigned short)((s_havok_sweep_endpoint *)((c_havok_sweep_endpoint_search *)&axis)->first_not_below(
			(s_havok_sweep_sort_entry *)(base + 1), last, (unsigned short)box.high[2]) - (base + 1));
	}

	// of those, the ones that overlap on y and z too
	havok_sweep_collect_overlaps(sweep, first_owner, bits, range, pairs, found, mode);
	g_havok_block_allocator->release_stack(bits, (words * sizeof(long) + 15) & ~15);
}

// sorts entries from low to high (both included) by key (src/havok_sweep_origin_shift.cpp)
struct s_havok_sort_entry;
struct s_havok_endpoint_order
{
};
void __cdecl havok_sweep_sort_endpoints(s_havok_sort_entry *entries, int low, int high, s_havok_endpoint_order order);

// sorts `count` entries by key
inline void havok_sweep_sort_batch_endpoints(s_havok_sort_entry *entries, int count)
{
	s_havok_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		havok_sweep_sort_endpoints(entries, 0, last, order);
	}
}

#endif
