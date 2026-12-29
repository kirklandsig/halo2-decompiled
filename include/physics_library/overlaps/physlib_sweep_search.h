/* The overlap search of the sweep, the physics library's search for overlapping boxes, and the sorting of
   endpoints before a batch of boxes joins an axis.
   physlib_sweep_find_overlap_pairs is the search. It finds the boxes that overlap query bounds by scanning x
   and testing the remaining axes, and reports pairs of owners or collects the boxes for further queries. */

#ifndef PHYSLIB_SWEEP_SEARCH_H
#define PHYSLIB_SWEEP_SEARCH_H

#include "physlib_sweep_quantization.h"
#include "physlib_referenced_objects.h"

enum
{
	k_physlib_sweep_byte_shift = 3, /* The bit array has one bit per box, so eight boxes to a byte. */
	k_physlib_sweep_alignment_mask = (1 << k_physlib_sweep_block_shift) - 1,
	k_physlib_sweep_words_per_block = 4,
	k_physlib_sweep_group_size = 4, /* The search takes this many bits at a time and skips a group with none set. */
	k_physlib_sweep_group_mask = 0xf
};

/* What the search does with each box it finds. */
enum
{
	PHYSLIB_SWEEP_REPORT_PAIRS, /* It appends a pair of owners to pairs. */
	PHYSLIB_SWEEP_COLLECT_BOXES /* It appends the address of the box to found. */
};

/* The sort passes this empty order object through its recursive calls. */
struct s_physlib_endpoint_order
{
};

/* Searches keep box addresses here. Batches also use these words for packed endpoints.
   The high bit of capacity marks borrowed storage. */
struct s_physlib_long_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_long_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_long_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long),
				k_physlib_array_block_tag);
		}
	}
};

/* An array of longs that starts with a block from the allocator's scratch stack. The destructor returns
   that block to the stack even if the array has grown into owned storage. */
struct s_physlib_stack_long_array : s_physlib_long_array
{
	long *stack_block;
	long stack_capacity; // Number of longs in the original block.

	s_physlib_stack_long_array(long capacity);
	~s_physlib_stack_long_array();
};

/* Returns size bytes from the allocator stack or from its overflow allocation. */
__forceinline void *physlib_sweep_allocate_query_bits(long size)
{
	c_physlib_memory_allocator *memory = g_physlib_block_allocator;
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

/* Checks the marked boxes on y and z and skips grid cells. Each match adds either an owner pair to pairs
   or the address of the box to found, as mode says. bits has one bit per box, set for an overlap on x.
   On y and z, range runs from the first slot at or above the lower bound to the last below the upper bound. */
__forceinline void physlib_sweep_collect_overlaps(c_physlib_axis_sweep *sweep, long *first_owner,
	long *bits, s_physlib_sweep_box const &range, s_physlib_sweep_pair_array *pairs,
	s_physlib_long_array *found, int mode)
{
	s_physlib_sweep_overlap_pair pair;
	pair.first = first_owner;
	s_physlib_sweep_box *group = sweep->elements.data;
	long *word = bits;
	long *end = bits + (sweep->elements.size >> k_physlib_sweep_word_shift) + 1;
	for (; word < end; group += k_physlib_sweep_boxes_per_word, word++)
	{
		unsigned long found_bits = *word;
		if (found_bits == 0)
		{
			continue;
		}
		s_physlib_sweep_box *other = group;
		do
		{
			if (found_bits & k_physlib_sweep_group_mask)
			{
#define PHYSLIB_SWEEP_TEST(k) \
				if (found_bits & (1 << k)) \
				{ \
					unsigned long apart; \
					physlib_sweep_has_yz_gap(other[k], range, apart); \
					if (!apart && (other[k].owner & k_physlib_sweep_cell_flag) == 0) \
					{ \
						if (mode == PHYSLIB_SWEEP_REPORT_PAIRS) \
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
				PHYSLIB_SWEEP_TEST(0)
				PHYSLIB_SWEEP_TEST(1)
				PHYSLIB_SWEEP_TEST(2)
				PHYSLIB_SWEEP_TEST(3)
#undef PHYSLIB_SWEEP_TEST
			}
			other += k_physlib_sweep_group_size;
			found_bits >>= k_physlib_sweep_group_size;
		} while (found_bits);
	}
}

/* Finds ordinary boxes that overlap the bounds and appends owner pairs or box addresses.
   mode chooses between the two. With PHYSLIB_SWEEP_REPORT_PAIRS each matching owner is paired with
   first_owner (null for a bounds query). With PHYSLIB_SWEEP_COLLECT_BOXES found must already have space
   for every match. */
__forceinline void physlib_sweep_find_overlap_pairs(c_physlib_axis_sweep *sweep, s_physlib_bounds const &bounds,
	long *first_owner, s_physlib_sweep_pair_array *pairs, s_physlib_long_array *found, int mode)
{
	int const count = sweep->elements.size;
	int const words = (count >> k_physlib_sweep_word_shift) + k_physlib_sweep_words_per_block;
	long *bits = (long *)physlib_sweep_allocate_query_bits(
		(words * sizeof(long) + k_physlib_sweep_alignment_mask) &
		~k_physlib_sweep_alignment_mask);
	physlib_sweep_clear_flag_blocks(bits, count >> k_physlib_sweep_byte_shift);
	s_physlib_bounds16 box;
	physlib_sweep_quantize_box(sweep, bounds, box);

	/* One bit per box records overlap on x. Before the query, toggle both ends to find the boxes
	   still open at its lower bound. Inside the query, keep those boxes and add any that start there. */
	{
		s_physlib_sweep_endpoint *endpoint = sweep->axes[0].data + 1;
		if (sweep->boundary_count)
		{
			/* Find the last original grid boundary at or below the query's lower x bound. If there is
			   none, scan from just after the sentinel. Otherwise mark the cell's box and the boxes on
			   its list. The cell's box is one quantized step wide. Its endpoints can shift with the sweep.
			   Clear the marks of boxes that start between its two endpoints. The scan starts just
			   after the lower endpoint and marks those boxes when it reaches them. */
			int const low_x = box.low[0];
			int const boundary = low_x >> (k_physlib_sweep_coordinate_bits - sweep->cell_shift);
			if (boundary > 0)
			{
				s_physlib_sweep_grid_cell *cell = &sweep->cells[boundary - 1];
				physlib_sweep_toggle_box_bit(bits, cell->box);
				unsigned short *held = cell->boxes.data;
				for (int remaining = cell->boxes.size - 1; remaining >= 0; remaining--)
				{
					physlib_sweep_toggle_box_bit(bits, *held);
					held++;
				}
				s_physlib_sweep_box &cell_box = sweep->elements.data[cell->box];
				endpoint = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_lower_x] + 1;
				{
					s_physlib_sweep_endpoint *end =
						sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_upper_x];
					while (endpoint < end)
					{
						if ((endpoint->value & k_physlib_sweep_upper_flag) == 0)
						{
							physlib_sweep_clear_box_bit(bits, endpoint->id);
						}
						endpoint++;
					}
				}
				endpoint = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_lower_x] + 1;
			}
		}
		while (endpoint->value < box.low[0])
		{
			physlib_sweep_toggle_box_bit(bits, endpoint->id);
			endpoint++;
		}
		while (endpoint->value < box.high[0])
		{
			if ((endpoint->value & k_physlib_sweep_upper_flag) == 0)
			{
				physlib_sweep_toggle_box_bit(bits, endpoint->id);
			}
			endpoint++;
		}
	}

	/* On y and z, use the first slot at or above the lower bound and the last slot below the upper bound.
	   This lets the sweep test overlap without inserting the query box. */
	s_physlib_sweep_box range;
	{
		s_physlib_sweep_axis &axis = sweep->axes[1];
		s_physlib_sweep_endpoint *base = axis.data;
		s_physlib_sweep_sort_entry *last = (s_physlib_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[_physlib_sweep_slot_lower_y] = (unsigned short)(
			(s_physlib_sweep_endpoint *)((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[1]) - base);
		range.slots[_physlib_sweep_slot_upper_y] = (unsigned short)(
			(s_physlib_sweep_endpoint *)((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last,
				(unsigned short)box.high[1]) - (base + 1));
	}
	{
		s_physlib_sweep_axis &axis = sweep->axes[2];
		s_physlib_sweep_endpoint *base = axis.data;
		s_physlib_sweep_sort_entry *last = (s_physlib_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[_physlib_sweep_slot_lower_z] = (unsigned short)(
			(s_physlib_sweep_endpoint *)((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[2]) - base);
		range.slots[_physlib_sweep_slot_upper_z] = (unsigned short)(
			(s_physlib_sweep_endpoint *)((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last,
				(unsigned short)box.high[2]) - (base + 1));
	}

	physlib_sweep_collect_overlaps(sweep, first_owner, bits, range, pairs, found, mode);
	g_physlib_block_allocator->release_stack(bits, (words * sizeof(long) + k_physlib_sweep_alignment_mask) &
		~k_physlib_sweep_alignment_mask);
}

/* Sorts the endpoints entries[low] through entries[high], both included, by their 16-bit coordinates. */
void __cdecl physlib_sweep_sort_endpoints(s_physlib_sweep_sort_entry *entries, int low, int high, s_physlib_endpoint_order order);

/* Sorts the new endpoints in place before merging them into an axis. */
inline void physlib_sweep_sort_batch_endpoints(s_physlib_sweep_sort_entry *entries, int count)
{
	s_physlib_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		physlib_sweep_sort_endpoints(entries, 0, last, order);
	}
}

#endif
