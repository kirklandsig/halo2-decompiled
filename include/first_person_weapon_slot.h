/* The first person state of the local users, and the search for a weapon in one user's two slots. */

#ifndef FIRST_PERSON_WEAPON_SLOT_H
#define FIRST_PERSON_WEAPON_SLOT_H

/* Returns the first matching slot or -1. Passing NONE as the weapon finds the first empty slot. */
long __fastcall first_person_user_find_weapon_slot(long user_index, long weapon_index);

#endif
