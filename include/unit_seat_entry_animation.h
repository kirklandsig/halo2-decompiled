/* The animations with which a unit enters a seat, and the test for whether it plays one of them. */

#ifndef UNIT_SEAT_ENTRY_ANIMATION_H
#define UNIT_SEAT_ENTRY_ANIMATION_H

/* Tells whether the unit's present animation is one of the five entry animations. */
bool __fastcall unit_animation_is_seat_entry(long object_index);

extern const long g_unit_seat_entry_animation_table[5];

#endif
