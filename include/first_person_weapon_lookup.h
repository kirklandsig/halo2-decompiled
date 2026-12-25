/* Lookups in the first person state of the local users: who holds a weapon object, and where the nodes of
   its model are. */

#ifndef FIRST_PERSON_WEAPON_LOOKUP_H
#define FIRST_PERSON_WEAPON_LOOKUP_H

struct transform4x3f;

/* Returns the last local user with this weapon in either slot, or NONE. Inactive slots count too. */
long __fastcall first_person_find_user_of_weapon(long weapon_index);

/* Returns the matrix of a node of a first person weapon, relative to the view. The user must hold the
   weapon; this is not checked. */
transform4x3f *__fastcall first_person_node_matrix_pointer(long user_index, long weapon_index, short node_index);

/* Gives the matrix of a node of a first person weapon in the world. The user must hold the weapon here
   too. */
void __fastcall first_person_node_matrix_to_world(
	long user_index, long weapon_index, short node_index, transform4x3f *world_matrix);

#endif
