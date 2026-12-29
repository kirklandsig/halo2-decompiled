// @flags /O2 /GL- /GX
// Finds the boxes in the physics world that overlap given bounds, and reorders all boxes along x.
// The sweep (physlib_axis_sweep.h) holds these boxes. It keeps the low and high endpoints of each box
// sorted on each axis.
// A slot is a position in one of these lists. Each box stores six slots, two per axis.
// Each grid cell lists boxes that overlap the interval from its x boundary
// to one quantized unit above it.
// Bounds queries return overlapping owners (physlib_sweep_query_bounds) or build sorted endpoint lists
// for later casts (physlib_sweep_collect_endpoints). physlib_sweep_reorder_boxes sorts the boxes along x
// while preserving references to them. The two functions at the top are helpers, the search for a
// coordinate on one axis and the sort that physlib_sweep_report_batch_pairs uses.
#include "physlib_sweep_search.h"
#include "physlib_referenced_objects.h"
#include <new>
#include "physlib_sweep_sorting.h"

enum { k_physlib_sweep_linear_scan_limit = 16 };

// Returns the first entry whose key is at least as large as the target. Halves the search range until
// its span is at most 16 entries, then scans forward. The scan can pass end and stops at the latest at
// the sentinel, the final entry whose key is at least as large as any search key.
// @retail 0x2dfec0
s_physlib_sweep_sort_entry *c_physlib_sweep_endpoint_search::first_not_below(s_physlib_sweep_sort_entry *begin, s_physlib_sweep_sort_entry *end, unsigned short key) const
{
	while (end - begin > k_physlib_sweep_linear_scan_limit)
	{
		s_physlib_sweep_sort_entry *middle = begin + ((end - begin) >> 1);
		if (middle->key < key)
		{
			begin = middle;
		}
		else
		{
			end = middle;
		}
	}
	while (begin->key < key)
	{
		begin++;
	}
	return begin;
}

// Sorts entries by ascending key, including both boundary indices.
// The batch supplies each box's lower x slot as its key.
// @retail 0x2dff20
void __cdecl physlib_sweep_sort_start_slots(s_physlib_sweep_sort_entry *entries, int low, int high, c_physlib_sweep_endpoint_search order)
{
	int j = high;
	int i = low;
	s_physlib_sweep_sort_entry pivot = entries[(low + high) >> 1];
	do
	{
		while (entries[i].key < pivot.key)
		{
			i++;
		}
		while (pivot.key < entries[j].key)
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) s_physlib_sweep_sort_entry swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		physlib_sweep_sort_start_slots(entries, low, j, order);
	}
	if (i < high)
	{
		physlib_sweep_sort_start_slots(entries, i, high, order);
	}
}

// Appends a pair for each ordinary box that overlaps the query bounds. Grid cells are skipped.
// The query bounds have no owner, so each pair has a null first owner and the matching owner second.
// @retail 0x2e10b0
void c_physlib_axis_sweep::physlib_sweep_query_bounds(s_physlib_bounds const *bounds, s_physlib_sweep_pair_array *pairs)
{
	long *first_owner = 0;
	physlib_sweep_find_overlap_pairs(this, *bounds, first_owner, pairs, 0, PHYSLIB_SWEEP_REPORT_PAIRS);
}

struct s_physlib_vector_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;
	s_physlib_vector_array();
	~s_physlib_vector_array();
};

struct s_physlib_stack_vector_array : s_physlib_vector_array
{
	__m128 *stack_block;
	long stack_capacity;
	s_physlib_stack_vector_array(long capacity);
	~s_physlib_stack_vector_array();
};

// The caller owns the storage for this list.
struct s_physlib_endpoint_list
{
	s_physlib_sweep_endpoint *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_endpoint_list(s_physlib_sweep_endpoint *storage, long capacity)
		: data(storage), size(0), capacity_and_flags(capacity | k_physlib_array_unowned_flag) {}

	void append(s_physlib_sweep_endpoint const &endpoint)
	{
		data[size] = endpoint;
		size++;
	}

	// Appends the lower or upper endpoint selected for this axis.
	void append_from(s_physlib_sweep_axis const &from, s_physlib_sweep_box const &box, int slot_selector)
	{
		append(from.data[box.slots[slot_selector]]);
	}
};

// The three axes share the storage immediately following the list headers.
struct s_physlib_overlap_endpoints
{
	s_physlib_endpoint_list axes[k_physlib_sweep_axis_count];
	s_physlib_sweep_endpoint storage[1];
};

// Converts the query bounds to six sweep endpoints. After quantization, clearing the low bit
// makes lower endpoints even and setting it makes upper endpoints odd.
__forceinline void physlib_sweep_quantize_query_bounds(c_physlib_axis_sweep const *sweep, s_physlib_bounds const &box, s_physlib_bounds16 &out)
{
	s_physlib_quantized_corner lower;
	s_physlib_quantized_corner upper;
	physlib_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_physlib_sweep_coordinate_floor, *(__m128 const *)g_physlib_sweep_box_ceiling, lower);
	physlib_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_physlib_sweep_coordinate_floor, *(__m128 const *)g_physlib_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & k_physlib_sweep_lower_mask;
	out.low[1] = lower.words[1] & k_physlib_sweep_lower_mask;
	out.low[2] = lower.words[2] & k_physlib_sweep_lower_mask;
	out.high[0] = upper.words[0] | k_physlib_sweep_upper_flag;
	out.high[1] = upper.words[1] | k_physlib_sweep_upper_flag;
	out.high[2] = upper.words[2] | k_physlib_sweep_upper_flag;
}

inline long physlib_sweep_list_count(s_physlib_indices const &boxes)
{
	return boxes.size;
}

// Checks the marked boxes on y and z and skips grid cells. Each match adds either an owner pair
// to pairs or the address of the box to found.
__forceinline void physlib_sweep_filter_endpoint_candidates(c_physlib_axis_sweep *sweep, long *first_owner, long *bits, s_physlib_sweep_box const *range,
	s_physlib_sweep_pair_array *pairs, s_physlib_long_array *found, int mode)
{
	s_physlib_sweep_overlap_pair pair;
	pair.first = first_owner;
	s_physlib_sweep_box *group = sweep->elements.data;
	long const words = (sweep->elements.size >> k_physlib_sweep_word_shift);
	long *word = bits;
	for (; word < bits + words + 1; group += k_physlib_sweep_boxes_per_word, word++)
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
				if ((found_bits >> k) & 1) \
				{ \
					unsigned long apart; \
					physlib_sweep_has_yz_gap(*range, other[k], apart); \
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

// Finds overlapping boxes, skips grid cells and appends owner pairs to pairs or box addresses to found.
// In box mode, found must already have room for every match.
// The steps and the result are those of physlib_sweep_find_overlap_pairs in physlib_sweep_search.h, which
// physlib_sweep_query_bounds calls. Only physlib_sweep_collect_endpoints uses this copy, always in box mode.
__forceinline void physlib_sweep_find_endpoint_boxes(c_physlib_axis_sweep *sweep, s_physlib_bounds const &bounds, long *first_owner,
	s_physlib_sweep_pair_array *pairs, s_physlib_long_array *found, int mode)
{
	int const count = sweep->elements.size;
	// The clear writes a full 16-byte block even when the bit count ends on a block boundary.
	int const words = (count >> k_physlib_sweep_word_shift) + k_physlib_sweep_words_per_block;
	long *bits = (long *)physlib_sweep_allocate_query_bits(
		(words * sizeof(long) + k_physlib_sweep_alignment_mask) & ~k_physlib_sweep_alignment_mask);
	physlib_sweep_clear_flag_blocks(bits, count >> k_physlib_sweep_byte_shift);
	s_physlib_bounds16 box;
	physlib_sweep_quantize_query_bounds(sweep, bounds, box);

	// One bit per box records overlap with the query on x.
	{
		s_physlib_sweep_endpoint *endpoint = sweep->axes[0].data + 1;
		if (sweep->boundary_count)
		{
			// Start after the sentinel or use the last grid boundary whose original coordinate
			// is at or below the lower x bound.
			// Mark the boundary box and its list, except boxes that start between its endpoints.
			// The scan picks those up from just after the boundary box's lower endpoint.
			int const low_x = box.low[0];
			int const cell_index = low_x >> (k_physlib_sweep_coordinate_bits - sweep->cell_shift);
			if (cell_index > 0)
			{
				s_physlib_sweep_grid_cell *cell = &sweep->cells[cell_index - 1];
				physlib_sweep_toggle_box_bit(bits, cell->box);
				unsigned short *held = cell->boxes.data;
				for (int remaining = physlib_sweep_list_count(cell->boxes) - 1; remaining >= 0; remaining--)
				{
					physlib_sweep_toggle_box_bit(bits, *held);
					held++;
				}
				s_physlib_sweep_box &cell_box = sweep->elements.data[cell->box];
				endpoint = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_lower_x] + 1;
				{
					s_physlib_sweep_endpoint *end = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_upper_x];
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
		// Toggle both ends up to the query's lower x bound to find the intervals still open there.
		while (endpoint->value < box.low[0])
		{
			physlib_sweep_toggle_box_bit(bits, endpoint->id);
			endpoint++;
		}

		// Inside the query, add newly opened intervals and keep those that close.
		while (endpoint->value < box.high[0])
		{
			if ((endpoint->value & k_physlib_sweep_upper_flag) == 0)
			{
				physlib_sweep_toggle_box_bit(bits, endpoint->id);
			}
			endpoint++;
		}
	}

	// On y and z, use the slots from the first endpoint at or above the lower bound to the last below the upper bound.
	// These slots let the sweep test overlaps without inserting the query box.
	s_physlib_sweep_box range;
	{
		s_physlib_sweep_axis &axis = sweep->axes[1];
		s_physlib_sweep_endpoint *base = axis.data;
		s_physlib_sweep_sort_entry *last = (s_physlib_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[_physlib_sweep_slot_lower_y] = (unsigned short)((s_physlib_sweep_endpoint *)
			((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[1]) - base);
		range.slots[_physlib_sweep_slot_upper_y] = (unsigned short)((s_physlib_sweep_endpoint *)
			((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.high[1]) - (base + 1));
	}
	{
		s_physlib_sweep_axis &axis = sweep->axes[2];
		s_physlib_sweep_endpoint *base = axis.data;
		s_physlib_sweep_sort_entry *last = (s_physlib_sweep_sort_entry *)(base + axis.size - 2);
		range.slots[_physlib_sweep_slot_lower_z] = (unsigned short)((s_physlib_sweep_endpoint *)
			((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.low[2]) - base);
		range.slots[_physlib_sweep_slot_upper_z] = (unsigned short)((s_physlib_sweep_endpoint *)
			((c_physlib_sweep_endpoint_search *)&axis)->first_not_below(
				(s_physlib_sweep_sort_entry *)(base + 1), last, (unsigned short)box.high[2]) - (base + 1));
	}

	physlib_sweep_filter_endpoint_candidates(sweep, first_owner, bits, &range, pairs, found, mode);
	g_physlib_block_allocator->release_stack(bits,
		(words * sizeof(long) + k_physlib_sweep_alignment_mask) & ~k_physlib_sweep_alignment_mask);
}

// Sorts count endpoints by coordinate, leaving the leading sentinel in place.
__forceinline void physlib_sweep_sort_collected_endpoints(s_physlib_sweep_endpoint *entries, int count)
{
	s_physlib_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		physlib_sweep_sort_endpoints((s_physlib_sweep_sort_entry *)(entries + 1), 0, last, order);
	}
}

// Finds the ordinary boxes that overlap bounds and writes their endpoints to lists, one sorted list per axis.
// Casts can scan these lists instead of the full axes. Each list starts with a sentinel
// at zero and ends with one at 0xfffc, even after an upper endpoint at 0xfffd.
// Grid cells contribute no endpoints. The caller supplies maximum_endpoint_bytes() bytes.
// @retail 0x2e3370
void c_physlib_axis_sweep::physlib_sweep_collect_endpoints(s_physlib_bounds const *bounds,
	s_physlib_overlap_endpoints *lists)
{
	s_physlib_stack_long_array found(elements.size);
	physlib_sweep_find_endpoint_boxes(this, *bounds, 0, 0, &found, PHYSLIB_SWEEP_COLLECT_BOXES);

	// Each box contributes two endpoints per axis in addition to the two sentinels.
	{
		s_physlib_sweep_endpoint *storage = lists->storage;
		long const capacity = found.size * 2 + 2;
		for (int axis = 0; axis < k_physlib_sweep_axis_count; axis++)
		{
			new (&lists->axes[axis]) s_physlib_endpoint_list(storage + axis * capacity, capacity);
		}
	}
	s_physlib_sweep_endpoint sentinel;
	sentinel.value = 0;
	sentinel.id = 0;
	lists->axes[0].append(sentinel);
	lists->axes[1].append(sentinel);
	lists->axes[2].append(sentinel);
	// In box mode the temporary list holds box addresses as machine words.
	s_physlib_sweep_box **kept = (s_physlib_sweep_box **)found.data;
	for (long remaining = found.size - 1; remaining >= 0; remaining--)
	{
		lists->axes[0].append_from(axes[0], **kept, _physlib_sweep_slot_lower_x);
		lists->axes[0].append_from(axes[0], **kept, _physlib_sweep_slot_upper_x);
		lists->axes[1].append_from(axes[1], **kept, _physlib_sweep_slot_lower_y);
		lists->axes[1].append_from(axes[1], **kept, _physlib_sweep_slot_upper_y);
		lists->axes[2].append_from(axes[2], **kept, _physlib_sweep_slot_lower_z);
		lists->axes[2].append_from(axes[2], **kept, _physlib_sweep_slot_upper_z);
		kept++;
	}
	s_physlib_endpoint_list *list = lists->axes;
	for (int axis = k_physlib_sweep_axis_count; axis != 0; axis--)
	{
		physlib_sweep_sort_collected_endpoints(list->data, list->size - 1);
		list++;
	}
	sentinel.value = k_physlib_sweep_max_coordinate;
	sentinel.id = 0;
	lists->axes[0].append(sentinel);
	lists->axes[1].append(sentinel);
	lists->axes[2].append(sentinel);
}

// The next two helpers write a box's new index to its owner or grid cell.
// Nothing calls them. physlib_sweep_reorder_boxes has the same step written out.
inline void physlib_sweep_set_box_index(s_physlib_sweep_box const &element, s_physlib_sweep_grid_cell *cells,
	long index)
{
	long owner = element.owner;
	if ((owner & k_physlib_sweep_cell_flag) == 0)
	{
		*(long *)owner = index;
	}
	else
	{
		((s_physlib_sweep_grid_cell *)((char *)cells + (owner & ~k_physlib_sweep_cell_flag)))->box =
			(unsigned short)index;
	}
}
inline void physlib_sweep_set_owner_index(long const &owner_ref, s_physlib_sweep_grid_cell *cells, long index)
{
	long owner = owner_ref;
	if ((owner & k_physlib_sweep_cell_flag) == 0)
	{
		*(long *)owner = index;
	}
	else
	{
		((s_physlib_sweep_grid_cell *)((char *)cells + (owner & ~k_physlib_sweep_cell_flag)))->box =
			(unsigned short)index;
	}
}
inline long physlib_sweep_list_count(s_physlib_sweep_axis const &list)
{
	return list.size;
}
inline void physlib_sweep_sort_box_keys(s_physlib_sweep_sort_entry *entries, int count)
{
	s_physlib_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		physlib_sweep_sort_box_order(entries, 0, last, order);
	}
}

// Sorts boxes by lower x, keeping the sentinel at index zero.
// Remaps box indices in ordinary owners, grid cells, their lists and endpoints.
// @retail 0x2e3b00
void c_physlib_axis_sweep::physlib_sweep_reorder_boxes()
{
	long const count = elements.size;
	// These arrays only lend their storage. Each vector of saved holds one box, and each long of order holds
	// a sort key with the lower x coordinate in value and the old box index in id.
	s_physlib_stack_vector_array saved(count);
	saved.size = count;
	s_physlib_stack_long_array order(count);
	order.size = count;
	s_physlib_stack_long_array remap(count);
	remap.size = count;
	for (long i = 0; i < elements.size; i++)
	{
		((s_physlib_sweep_box *)saved.data)[i] = elements.data[i];
		((s_physlib_sweep_endpoint *)order.data)[i].value = axes[0].data[elements.data[i].slots[_physlib_sweep_slot_lower_x]].value;
		((s_physlib_sweep_endpoint *)order.data)[i].id = (unsigned short)i;
	}

	// After sorting, order gives the old index at each new position. Build the reverse map as we copy.
	physlib_sweep_sort_box_keys((s_physlib_sweep_sort_entry *)(order.data + 1), order.size - 1);
	for (long i = 0; i < elements.size; i++)
	{
		remap.data[((s_physlib_sweep_endpoint *)order.data)[i].id] = i;
		elements.data[i] = ((s_physlib_sweep_box *)saved.data)[((s_physlib_sweep_endpoint *)order.data)[i].id];
	}

	// An even owner points to the box index. An odd owner marks a grid cell. Without the low bit it is the
	// byte offset into cells.
	for (long i = 1; i < elements.size; i++)
	{
		s_physlib_sweep_box const &element = elements.data[i];
		long const owner = element.owner;
		if ((owner & k_physlib_sweep_cell_flag) == 0)
		{
			*(long *)elements.data[i].owner = i;
		}
		else
		{
			((s_physlib_sweep_grid_cell *)((char *)cells + (owner & ~k_physlib_sweep_cell_flag)))->box =
				(unsigned short)i;
		}
	}
	for (long i = 0; i < boundary_count; i++)
	{
		s_physlib_sweep_grid_cell &cell = cells[i];
		for (long j = physlib_sweep_list_count(cell.boxes) - 1; j >= 0; j--)
		{
			cell.boxes.data[j] = (unsigned short)remap.data[cell.boxes.data[j]];
		}
	}
	for (long axis = 0; axis < k_physlib_sweep_axis_count; axis++)
	{
		s_physlib_sweep_endpoint *endpoint = axes[axis].data;
		for (long i = 0; i < physlib_sweep_list_count(axes[axis]); i++, endpoint++)
		{
			endpoint->id = (unsigned short)remap.data[endpoint->id];
		}
	}
}
