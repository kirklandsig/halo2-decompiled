/* A rider can start a seat entry from five different animations. */

#ifndef UNIT_SEAT_ENTRY_ANIMATION_H
#define UNIT_SEAT_ENTRY_ANIMATION_H

enum { k_seat_entry_animation_count = 5 };

extern const long g_unit_seat_entry_animation_table[k_seat_entry_animation_count];

/* Tests the current animation set. The first entry also leads into poses such as taking cover. */
bool __fastcall unit_animation_is_seat_entry(long object_index);

#endif
