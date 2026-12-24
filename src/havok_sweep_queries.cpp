// @flags /O2 /GL- /GX
// Havok (third-party physics library): the three-axis sweep's sorted
// endpoint helpers (havok_axis_sweep.h): the first entry of a sorted range
// whose 16-bit key is not below a given key (halving while the range is
// longer than 16 entries, then stepping) and a sort by key; then the search
// for every box a bounds overlaps and the one that collects the endpoints of
// the boxes it finds (with the reorder of the boxes after it), which call the
// first one and follow it here, so that their compile sees that the call leaves
// memory alone.
#include "havok_sweep_search.h"
#include "havok_referenced_objects.h"
#include <new>

// @retail 0x2dfec0
s_havok_sweep_sort_entry *c_havok_sweep_endpoint_search::first_not_below(s_havok_sweep_sort_entry *begin, s_havok_sweep_sort_entry *end, unsigned short key) const
{
	while (end - begin > 16)
	{
		s_havok_sweep_sort_entry *middle = begin + ((end - begin) >> 1);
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

// sorts the entries from low to high (both included) by key
// @retail 0x2dff20
void __cdecl havok_sweep_sort_start_slots(s_havok_sweep_sort_entry *entries, int low, int high, c_havok_sweep_endpoint_search order)
{
	int j = high;
	int i = low;
	s_havok_sweep_sort_entry pivot = entries[(low + high) >> 1];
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
				__declspec(align(16)) s_havok_sweep_sort_entry swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		havok_sweep_sort_start_slots(entries, low, j, order);
	}
	if (i < high)
	{
		havok_sweep_sort_start_slots(entries, i, high, order);
	}
}

// every box the bounds overlap, as pairs with no first owner
// @retail 0x2e10b0
void c_havok_axis_sweep::havok_sweep_query_bounds(s_havok_sweep_bounds const *bounds, s_havok_pairs *pairs)
{
	long *first_owner = 0;
	havok_sweep_find_overlap_pairs(this, *bounds, first_owner, pairs, 0, SEARCH_REPORT_PAIRS_2E1090);
}

struct s_havok_vector_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;
	s_havok_vector_array();
	~s_havok_vector_array();
};

struct s_havok_stack_vector_array : s_havok_vector_array
{
	__m128 *stack_block;
	long stack_capacity;
	s_havok_stack_vector_array(long capacity);
	~s_havok_stack_vector_array();
};

void __cdecl havok_sweep_sort_box_order(s_havok_sort_entry *entries, int low, int high, s_havok_endpoint_order context);


// a list of endpoints over storage it does not own
struct s_havok_endpoint_list
{
	s_havok_sweep_endpoint *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_endpoint_list(s_havok_sweep_endpoint *storage, long capacity) : data(storage), size(0), capacity_and_flags(capacity | 0x80000000) {}

	void append(s_havok_sweep_endpoint const &endpoint)
	{
		data[size] = endpoint;
		size++;
	}
	// a copy of `from`'s endpoint at `index`, after the last one
	void append_from(s_havok_sweep_axis const &from, s_havok_sweep_box const &box, int slot)
	{
		append(from.data[box.slots[slot]]);
	}
};

// the three lists, and the storage that follows them
struct s_havok_overlap_endpoints
{
	s_havok_endpoint_list axes[3];
	s_havok_sweep_endpoint storage[1];
};

// a box quantized: its lower words (the low bit cleared) and its upper words
// (the low bit set), widened to 32 bits
struct __declspec(align(16)) s_havok_quantized_bounds
{
	unsigned long low[4];
	unsigned long high[4];
};

// both corners of a box, the lower one rounded down to an even word and the
// upper one up to an odd word
__forceinline void havok_sweep_quantize_query_bounds(c_havok_axis_sweep const *sweep, s_havok_sweep_bounds const &box, s_havok_quantized_bounds &out)
{
	s_havok_quantized_corner lower;
	s_havok_quantized_corner upper;
	havok_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, lower);
	havok_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & 0xfffe;
	out.low[1] = lower.words[1] & 0xfffe;
	out.low[2] = lower.words[2] & 0xfffe;
	out.high[0] = upper.words[0] | 1;
	out.high[1] = upper.words[1] | 1;
	out.high[2] = upper.words[2] | 1;
}

// how many boxes a cell holds
inline long havok_sweep_list_count(s_havok_indices const &boxes)
{
	return boxes.size;
}

// of the boxes whose bits are set, each (not a grid cell's) that overlaps `range`
// on y and z: as a pair with `first_owner` appended to `pairs`, or its address
// appended to `found`
__forceinline void havok_sweep_filter_endpoint_candidates(c_havok_axis_sweep *sweep, long *first_owner, long *bits, s_havok_sweep_box const *range,
	s_havok_pairs *pairs, s_havok_long_array *found, int mode)
{
	s_havok_sweep_overlap_pair pair;
	pair.first = first_owner;
	s_havok_sweep_box *group = sweep->elements.data;
	long const words = (sweep->elements.size >> 5);
	long *word = bits;
	for (; word < bits + words + 1; group += 32, word++)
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
#define SEARCH_TEST_2E1090(k) \
				if ((found_bits >> k) & 1) \
				{ \
					unsigned long apart; \
					havok_sweep_has_yz_gap(*range, other[k], apart); \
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
__forceinline void havok_sweep_find_endpoint_boxes(c_havok_axis_sweep *sweep, s_havok_sweep_bounds const &bounds, long *first_owner,
	s_havok_pairs *pairs, s_havok_long_array *found, int mode)
{
	int const count = sweep->elements.size;
	int const words = (count >> 5) + 4;
	long *bits = (long *)havok_sweep_allocate_query_bits((words * sizeof(long) + 15) & ~15);
	havok_sweep_clear_flag_blocks(bits, count >> 3);
	s_havok_quantized_bounds box;
	havok_sweep_quantize_query_bounds(sweep, bounds, box);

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
				for (int remaining = havok_sweep_list_count(cell->boxes) - 1; remaining >= 0; remaining--)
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
	havok_sweep_filter_endpoint_candidates(sweep, first_owner, bits, &range, pairs, found, mode);
	g_havok_block_allocator->release_stack(bits, (words * sizeof(long) + 15) & ~15);
}

// sorts the entries after the first by key
__forceinline void havok_sweep_sort_collected_endpoints(s_havok_sweep_endpoint *entries, int count)
{
	s_havok_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		havok_sweep_sort_endpoints((s_havok_sort_entry *)(entries + 1), 0, last, order);
	}
}

// the endpoints of every box the bounds overlap (not the grid cells'), one
// list per axis, each sorted between a sentinel at each end
// @retail 0x2e3370
void c_havok_axis_sweep::havok_sweep_collect_endpoints(s_havok_sweep_bounds const *bounds, s_havok_overlap_endpoints *lists)
{
	s_havok_stack_long_array found(elements.size);
	havok_sweep_find_endpoint_boxes(this, *bounds, 0, 0, &found, SEARCH_COLLECT_BOXES_2E1090);

	// two endpoints for each box, and a sentinel at each end
	{
		s_havok_sweep_endpoint *storage = lists->storage;
		long const capacity = found.size * 2 + 2;
		for (int axis = 0; axis < 3; axis++)
		{
			new (&lists->axes[axis]) s_havok_endpoint_list(storage + axis * capacity, capacity);
		}
	}
	s_havok_sweep_endpoint sentinel;
	sentinel.value = 0;
	sentinel.id = 0;
	lists->axes[0].append(sentinel);
	lists->axes[1].append(sentinel);
	lists->axes[2].append(sentinel);
	s_havok_sweep_box **kept = (s_havok_sweep_box **)found.data;
	for (long remaining = found.size - 1; remaining >= 0; remaining--)
	{
		lists->axes[0].append_from(axes[0], **kept, 4);
		lists->axes[0].append_from(axes[0], **kept, 5);
		lists->axes[1].append_from(axes[1], **kept, 0);
		lists->axes[1].append_from(axes[1], **kept, 2);
		lists->axes[2].append_from(axes[2], **kept, 1);
		lists->axes[2].append_from(axes[2], **kept, 3);
		kept++;
	}
	s_havok_endpoint_list *list = lists->axes;
	for (int axis = 3; axis != 0; axis--)
	{
		havok_sweep_sort_collected_endpoints(list->data, list->size - 1);
		list++;
	}
	sentinel.value = 0xfffc;
	sentinel.id = 0;
	lists->axes[0].append(sentinel);
	lists->axes[1].append(sentinel);
	lists->axes[2].append(sentinel);
}

inline void havok_sweep_set_box_index(s_havok_sweep_box const &element, s_havok_sweep_grid_cell *cells, long index)
{
	long owner = element.owner;
	if ((owner & 1) == 0)
	{
		*(long *)owner = index;
	}
	else
	{
		((s_havok_sweep_grid_cell *)((char *)cells + (owner & ~1)))->box = (unsigned short)index;
	}
}
inline void havok_sweep_set_owner_index(long const &owner_ref, s_havok_sweep_grid_cell *cells, long index)
{
	long owner = owner_ref;
	if ((owner & 1) == 0)
	{
		*(long *)owner = index;
	}
	else
	{
		((s_havok_sweep_grid_cell *)((char *)cells + (owner & ~1)))->box = (unsigned short)index;
	}
}
// how many endpoints a list holds
inline long havok_sweep_list_count(s_havok_sweep_axis const &list)
{
	return list.size;
}
// sorts `count` entries by key
inline void havok_sweep_sort_box_keys(s_havok_sort_entry *entries, int count)
{
	s_havok_endpoint_order order = {};
	if (count > 1)
	{
		int const last = count - 1;
		havok_sweep_sort_box_order(entries, 0, last, order);
	}
}

// Renumbers the boxes in the order of their lower x end and updates owners, cells and endpoints.
// @retail 0x2e3b00
void c_havok_axis_sweep::havok_sweep_reorder_boxes()
{
	long const count = elements.size;
	s_havok_stack_vector_array saved(count);
	saved.size = count;
	s_havok_stack_long_array order(count);
	order.size = count;
	s_havok_stack_long_array remap(count);
	remap.size = count;
	for (long i = 0; i < elements.size; i++)
	{
		((s_havok_sweep_box *)saved.data)[i] = elements.data[i];
		((s_havok_sweep_endpoint *)order.data)[i].value = axes[0].data[elements.data[i].slots[4]].value;
		((s_havok_sweep_endpoint *)order.data)[i].id = (unsigned short)i;
	}
	havok_sweep_sort_box_keys((s_havok_sort_entry *)(order.data + 1), order.size - 1);
	for (long i = 0; i < elements.size; i++)
	{
		remap.data[((s_havok_sweep_endpoint *)order.data)[i].id] = i;
		elements.data[i] = ((s_havok_sweep_box *)saved.data)[((s_havok_sweep_endpoint *)order.data)[i].id];
	}
	for (long i = 1; i < elements.size; i++)
	{
		s_havok_sweep_box const &element = elements.data[i];
		long const owner = element.owner;
		if ((owner & 1) == 0)
		{
			*(long *)elements.data[i].owner = i;
		}
		else
		{
			((s_havok_sweep_grid_cell *)((char *)cells + (owner & ~1)))->box = (unsigned short)i;
		}
	}
	for (long i = 0; i < cells_used; i++)
	{
		s_havok_sweep_grid_cell &cell = cells[i];
		for (long j = havok_sweep_list_count(cell.boxes) - 1; j >= 0; j--)
		{
			cell.boxes.data[j] = (unsigned short)remap.data[cell.boxes.data[j]];
		}
	}
	for (long axis = 0; axis < 3; axis++)
	{
		s_havok_sweep_endpoint *endpoint = axes[axis].data;
		for (long i = 0; i < havok_sweep_list_count(axes[axis]); i++, endpoint++)
		{
			endpoint->id = (unsigned short)remap.data[endpoint->id];
		}
	}
}
