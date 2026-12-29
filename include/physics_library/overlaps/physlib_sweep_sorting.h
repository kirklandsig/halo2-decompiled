/* The sweep sorts endpoint slots for batch removal. A separate operation reorders boxes by
   their lower x coordinates. physlib_sweep_search.h declares the sort of endpoints by coordinate. */

#ifndef PHYSLIB_SWEEP_SORTING_H
#define PHYSLIB_SWEEP_SORTING_H

/* The empty order object of physlib_sweep_sort_slots. */
struct s_physlib_slot_order
{
};
struct s_physlib_sweep_sort_entry;
struct s_physlib_endpoint_order;

/* Sorts the slot numbers entries[low] through entries[high], both included, in ascending order.
   The order object is empty. The sort only passes it through its recursive calls. */
void __cdecl physlib_sweep_sort_slots(unsigned short *entries, int low, int high, s_physlib_slot_order order);

/* Sorts the box indices in entries[low] through entries[high], both included, by the lower x coordinate of each box.
   Each entry holds the lower x coordinate in key and the old box index in id.
   The caller uses the sorted indices to move the boxes. */
void __cdecl physlib_sweep_sort_box_order(
	s_physlib_sweep_sort_entry *entries, int low, int high, s_physlib_endpoint_order order);

#endif
