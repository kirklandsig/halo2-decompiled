// @flags /O1 /Oi /arch:SSE /Ob1 /Gr
/* Choosing the unit whose first person view a local user sees. The rest of that state is in
   first_person_users.cpp. */

#include "base_definitions.h"
#include "first_person_storage.h"

#define MAXIMUM_FIRST_PERSON_WEAPONS 2
#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	_first_person_user_active_bit = 0
};

/* the start of a local user's first person state (s_first_person_user in first_person_users.cpp) */
struct s_first_person_user_head
{
	dword flags;
	long unit_index;
	long character_index;
	byte unknown00c[0x20cc - 0xc];
};

#define first_person_users ((s_first_person_user_head *)g_first_person_users)

void first_person_weapon_set_active(long user_index, long equipped_slot_index, bool active);
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index);

/* Shows the first person view of another unit, or of none for NONE, and sets both weapon slots up for it.
   character_index is the player representation from first_person_character_from_player. */
// @retail 0x1682bf
inline void first_person_user_set_unit(long unit_index, long user_index, long character_index)
{
	s_first_person_user_head *user = &first_person_users[user_index];

	if (user->unit_index != unit_index)
	{
		long equipped_slot_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			first_person_weapon_set_active(user_index, equipped_slot_index, false);
		}
		SET_FLAG(user->flags, _first_person_user_active_bit, false);
		user->unit_index = unit_index;
		user->character_index = character_index;
		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			first_person_weapon_rebuild(user_index, equipped_slot_index);
		}
	}
}

// Leaves a user's first person view without a unit.
// @retail 0x1682af
void first_person_user_clear_unit(long user_index)
{
	first_person_user_set_unit(NONE, user_index, NONE);
}
