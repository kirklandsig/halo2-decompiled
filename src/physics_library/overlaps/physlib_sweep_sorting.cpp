// @flags /O2 /GL-
// Three of the sweep's sorting routines: endpoint slots, endpoints by their coordinate, and boxes by their lower x.
// The sort of batch entries by lower x slot is physlib_sweep_sort_start_slots in physlib_sweep_queries.cpp.
// Each is a quicksort. It splits the range around the value of its middle entry and then sorts both parts.
// The order object is empty and only passed on. The alignment of each swap gives the function the stack frame
// of the original.

#include <xmmintrin.h>
#include "physlib_sweep_search.h"
#include "physlib_sweep_sorting.h"

// Sorts the slot numbers entries[low] through entries[high], both included, in ascending order.
// @retail 0x2e01c0
void __cdecl physlib_sweep_sort_slots(unsigned short *entries, int low, int high, s_physlib_slot_order order)
{
	int j = high;
	int i = low;
	unsigned short pivot = entries[(low + high) >> 1];
	do
	{
		while (entries[i] < pivot)
		{
			i++;
		}
		while (pivot < entries[j])
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				__declspec(align(16)) unsigned short swap = entries[j];
				entries[j] = entries[i];
				entries[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		physlib_sweep_sort_slots(entries, low, j, order);
	}
	if (i < high)
	{
		physlib_sweep_sort_slots(entries, i, high, order);
	}
}

// Sorts the endpoints entries[low] through entries[high], both included, by their 16-bit coordinates.
// @retail 0x2e0250
void __cdecl physlib_sweep_sort_endpoints(s_physlib_sweep_sort_entry *entries, int low, int high, s_physlib_endpoint_order order)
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
		physlib_sweep_sort_endpoints(entries, low, j, order);
	}
	if (i < high)
	{
		physlib_sweep_sort_endpoints(entries, i, high, order);
	}
}

// Sorts the box indices in entries[low] through entries[high], both included, by the lower x coordinate of each box.
// The caller uses the sorted indices to move the boxes.
// @retail 0x2e02d0
void __cdecl physlib_sweep_sort_box_order(s_physlib_sweep_sort_entry *entries, int low, int high, s_physlib_endpoint_order order)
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
		physlib_sweep_sort_box_order(entries, low, j, order);
	}
	if (i < high)
	{
		physlib_sweep_sort_box_order(entries, i, high, order);
	}
}
