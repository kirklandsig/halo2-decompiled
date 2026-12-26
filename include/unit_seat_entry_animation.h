/* Of five seat entry animations, the game chooses the usable one that starts nearest the rider. */

#ifndef UNIT_SEAT_ENTRY_ANIMATION_H
#define UNIT_SEAT_ENTRY_ANIMATION_H

enum { k_seat_entry_animation_count = 5 };

extern const long g_unit_seat_entry_animation_table[k_seat_entry_animation_count];

/* True if the current animation set appears in the table. The first entry, _animation_enter,
   also matches poses such as taking cover. */
bool __fastcall unit_animation_is_seat_entry(long object_index);

#endif
