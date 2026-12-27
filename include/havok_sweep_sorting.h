/* The sweep sorts endpoint slots for batch removal. A separate operation reorders boxes by
   their lower x coordinates. */

#ifndef HAVOK_SWEEP_SORTING_H
#define HAVOK_SWEEP_SORTING_H

struct s_havok_slot_order
{
};
struct s_havok_sweep_sort_entry;
struct s_havok_endpoint_order;

/* Sorts slot numbers in ascending order, including both boundary indices. */
void __cdecl havok_sweep_sort_slots(unsigned short *entries, int low, int high, s_havok_slot_order order);

/* Sorts box indices by the lower x coordinate of each box, including both boundary indices.
   The caller uses the sorted indices to move the boxes. */
void __cdecl havok_sweep_sort_box_order(
	s_havok_sweep_sort_entry *entries, int low, int high, s_havok_endpoint_order context);

#endif
