// @flags /O1 /Gr
/* Lookups in the first person state of the local users: who holds a weapon object, and where the nodes of its
   model are. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "real_math_types.h"
#include "first_person_weapon_lookup.h"
#include "first_person_weapon_slot.h"
#include "matrix_products.h"

// Returns the last local user with this weapon in either slot, or NONE. Inactive slots count too.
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

__declspec(noinline) bool first_person_user_has_weapon(long user_index, long weapon_index);

// Checks the stored weapon index even when the user is outside first person view.
// @retail 0x166283
bool first_person_user_has_weapon(long user_index, long weapon_index)
{
	bool result = false;

	if (user_index != NONE && first_person_user_find_weapon_slot(user_index, weapon_index) != NONE)
		result = true;
	return result;
}

// The caller must already have found the weapon on this user. The node is relative to the view.
// @retail 0x1664a5
transform4x3f *first_person_node_matrix_pointer(long user_index, long weapon_index, short node_index)
{
	long slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

	return &first_person_users[user_index].weapons[slot_index].nodes[node_index];
}

// Apply the view transform to place the weapon node in the world.
// @retail 0x1664da
void first_person_node_matrix_to_world(long user_index, long weapon_index, short node_index, transform4x3f *out)
{
	s_first_person_user *user = &first_person_users[user_index];
	long slot_index = first_person_user_find_weapon_slot(user_index, weapon_index);

	matrix4x3_concatenate(&user->matrix, &user->weapons[slot_index].nodes[node_index], out);
}
