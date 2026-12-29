// @flags /O1 /Gr

#include "base_definitions.h"
#include "first_person_storage.h"
#include "real_math_types.h"
#include "first_person_weapon_lookup.h"
#include "first_person_weapon_slot.h"
#include "matrix_products.h"

// Lookups in the local users' first person weapon slots. Effects use them to find who holds a weapon
// and where its model nodes (moving parts) are in the view and in the world.
// Each user has two slots, one for each hand. A slot is inactive while the view does not draw its weapon.

// Returns the last local user with this weapon in either slot, or NONE. Inactive slots count too.
// Passing NONE finds the last user with an empty slot.
// @retail 0x166244
long first_person_find_user_of_weapon(long weapon_index)
{
	long matching_group_index = NONE;

	for (long user_index = 0; user_index < MAXIMUM_FIRST_PERSON_USERS; user_index++)
	{
		for (long slot_index = 0; slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; slot_index++)
		{
			if (weapon_index == first_person_users[user_index].weapons[slot_index].weapon_index)
			{
				matching_group_index = user_index;
				break;
			}
		}
	}
	return matching_group_index;
}

// Declared before its definition with noinline, so that effects check who holds a weapon in a separate
// call, as in the original's code.
__declspec(noinline) bool first_person_user_has_weapon(long user_index, long weapon_index);

// Returns true if either slot of this user holds the requested weapon.
// Inactive slots count even outside first person view. Passing NONE as the weapon
// tests for an empty slot. A user index of NONE gives false.
// @retail 0x166283
bool first_person_user_has_weapon(long user_index, long weapon_index)
{
	bool result = false;

	if (user_index != NONE && first_person_user_find_weapon_slot(user_index, weapon_index) != NONE)
		result = true;
	return result;
}

// Returns a pointer to the matrix of a first person weapon node relative to the view.
// The caller must already have found the weapon on this user.
// @retail 0x1664a5
transform4x3f *first_person_node_matrix_pointer(long user_index, long weapon_index, short node_index)
{
	long slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

	return &first_person_users[user_index].weapons[slot_index].nodes[node_index];
}

// Writes the matrix of a first person weapon node in the world, by the user's view transform.
// The caller must already have found the weapon on this user.
// @retail 0x1664da
void first_person_node_matrix_to_world(long user_index, long weapon_index, short node_index, transform4x3f *world_matrix)
{
	s_first_person_user *user = &first_person_users[user_index];
	long slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

	matrix4x3_concatenate(&user->matrix, &user->weapons[slot_index].nodes[node_index], world_matrix);
}
