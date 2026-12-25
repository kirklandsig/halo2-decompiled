// @flags /O1 /Gr
/* The first person state of the local users, and the search for a weapon in one user's two slots. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "first_person_weapon_slot.h"

/* Each key holds the weapon_index of an s_first_person_weapon in first_person_users.cpp. */
struct s_first_person_slot_view
{
	long key;
	byte unknown04[0x1010 - 4];
};

struct s_first_person_slots_view
{
	byte unknown00[0x10];
	s_first_person_slot_view entries[2];
	byte pad[0x20cc - 0x10 - 2 * 0x1010];
};

typedef char assert_first_person_group_size[(sizeof(s_first_person_slots_view) == 0x20cc) ? 1 : -1];

void *g_first_person_users;

// Returns the first matching slot or -1. Passing NONE as the weapon finds the first empty slot.
// @retail 0x16658d
long first_person_user_find_weapon_slot(long group_index, long key)
{
	long result = NONE;

	if (group_index != NONE)
	{
		s_first_person_slots_view *group = &(static_cast<s_first_person_slots_view *>(::g_first_person_users))[group_index];
		long i = 0;

		do
		{
			if (group->entries[i].key == key)
			{
				result = i;
				break;
			}
			i++;
		}
		while (i < 2);
	}

	return result;
}