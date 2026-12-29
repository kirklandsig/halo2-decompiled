/* Finding a local user who holds a weapon and placing its animation graph nodes in the view or the world. */

#ifndef FIRST_PERSON_WEAPON_LOOKUP_H
#define FIRST_PERSON_WEAPON_LOOKUP_H

struct transform4x3f;

/* Returns the last local user with this weapon in either slot, or NONE. Inactive slots count too.
   Passing NONE finds the last user with an empty slot. */
long __fastcall first_person_find_user_of_weapon(long weapon_index);

/* Returns a pointer into the slot's view-relative node array. Both node lookups require a weapon
   held by this user and a valid index into the weapon's animation graph. Neither checks these indices.
   Use weapon_node_map in s_first_person_weapon to convert a weapon model node index to a graph index. */
transform4x3f *__fastcall first_person_node_matrix_pointer(long user_index, long weapon_index, short node_index);

/* Applies the user's view transform to write the node matrix in world space. */
void __fastcall first_person_node_matrix_to_world(
	long user_index, long weapon_index, short node_index, transform4x3f *world_matrix);

#endif
