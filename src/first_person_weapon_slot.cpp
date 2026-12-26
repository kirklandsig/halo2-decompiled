// @flags /O1 /Gr
/* The first person state of the local users, and the search for a weapon in one user's two slots. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "first_person_weapon_slot.h"

void *g_first_person_users;

// Returns the user's first slot holding the weapon, or NONE if neither does.
// Inactive slots still count. Passing NONE finds the first empty slot.
// @retail 0x16658d
long first_person_user_find_weapon_slot(long user_index, long weapon_index)
{
	long matching_slot = NONE;

	if (user_index != NONE)
	{
		s_first_person_user *user = &first_person_users[user_index];
		long slot_index = 0;

		do
		{
			if (user->weapons[slot_index].weapon_index == weapon_index)
			{
				matching_slot = slot_index;
				break;
			}
			slot_index++;
		}
		while (slot_index < MAXIMUM_FIRST_PERSON_WEAPONS);
	}

	return matching_slot;
}
