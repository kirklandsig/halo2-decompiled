/* Finding a weapon or an empty hand in a local user's first person view. */

#ifndef FIRST_PERSON_WEAPON_SLOT_H
#define FIRST_PERSON_WEAPON_SLOT_H

/* Returns the first matching slot, including inactive slots, or NONE for no match or no user.
   Passing NONE as the weapon finds the first empty slot. */
long __fastcall first_person_user_find_weapon_slot(long user_index, long weapon_index);

#endif
