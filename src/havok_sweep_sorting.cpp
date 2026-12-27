// @flags /O2 /GL-
// The sweep's three sorting routines: endpoint slots, endpoints by their coordinate, and boxes by their lower x.

#include <xmmintrin.h>
#include "havok_sweep_search.h"
#include "havok_sweep_sorting.h"

// Sorts slot numbers in ascending order, including both boundary indices.
// @retail 0x2e01c0
void __cdecl havok_sweep_sort_slots(unsigned short *entries, int low, int high, s_havok_slot_order order)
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
		havok_sweep_sort_slots(entries, low, j, order);
	}
	if (i < high)
	{
		havok_sweep_sort_slots(entries, i, high, order);
	}
}

// Sorts endpoints by their 16-bit coordinates, including both boundary indices.
// @retail 0x2e0250
void __cdecl havok_sweep_sort_endpoints(s_havok_sweep_sort_entry *entries, int low, int high, s_havok_endpoint_order order)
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
		havok_sweep_sort_endpoints(entries, low, j, order);
	}
	if (i < high)
	{
		havok_sweep_sort_endpoints(entries, i, high, order);
	}
}

// Sorts box indices by the lower x coordinate of each box, including both boundary indices.
// The caller uses the sorted indices to move the boxes.
// @retail 0x2e02d0
void __cdecl havok_sweep_sort_box_order(s_havok_sweep_sort_entry *entries, int low, int high, s_havok_endpoint_order context)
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
		havok_sweep_sort_box_order(entries, low, j, context);
	}
	if (i < high)
	{
		havok_sweep_sort_box_order(entries, i, high, context);
	}
}
