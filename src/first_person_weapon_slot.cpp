// @flags /O1 /Gr
/* FIRST_PERSON_WEAPON_SLOT.CPP */

#include "base_definitions.h"
#include "first_person_storage.h"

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

void *g_4e9bc8;
/* This lookup indexes the allocation as 0x20cc-byte groups. */
#define g_4e9bc8 (static_cast<s_first_person_slots_view *>(::g_4e9bc8))

// Returns which of a user's two first person weapons is the given weapon object, or -1.
// @retail 0x16658d
long first_person_user_find_weapon_slot(long group_index, long key)
{
	long result = NONE;

	if (group_index != NONE)
	{
		s_first_person_slots_view *group = &g_4e9bc8[group_index];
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