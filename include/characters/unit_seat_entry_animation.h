/* Lists the five seat entry animations and declares the test for whether a unit is playing one.
   The table holds their names as string handles (string_handles.h).
   Of these five, the game chooses the usable one that starts nearest the rider. */

#ifndef UNIT_SEAT_ENTRY_ANIMATION_H
#define UNIT_SEAT_ENTRY_ANIMATION_H

enum { k_seat_entry_animation_count = 5 };

extern const long g_unit_seat_entry_animation_table[k_seat_entry_animation_count];

/* Returns true if the unit's requested animation set has a name from the table, even if idle plays instead.
   The first entry, _animation_enter, also matches poses such as taking cover. */
bool __fastcall unit_animation_is_seat_entry(long object_index);

#endif
