// @flags /O1 /Oi /arch:SSE /Ob1 /Gr
/* Choosing the unit whose first person view a local user sees. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "first_person_users.h"
#include "first_person_user_unit.h"

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Sets the unit whose first person view the user sees, or clears it for NONE.
// A change of unit rebuilds both weapon slots. A new representation for the same unit has no effect.
// @retail 0x1682bf
inline void first_person_user_set_unit(long unit_index, long user_index, long representation_index)
{
	s_first_person_user *user = &first_person_users[user_index];

	if (user->unit_index != unit_index)
	{
		long equipped_slot_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			first_person_weapon_set_active(user_index, equipped_slot_index, false);
		}
		// A turn between two different units should never contribute to weapon sway.
		SET_FLAG(user->flags, _first_person_user_has_last_angles_bit, false);
		user->unit_index = unit_index;
		user->representation_index = representation_index;

		for (equipped_slot_index = 0; equipped_slot_index < MAXIMUM_FIRST_PERSON_WEAPONS; equipped_slot_index++)
		{
			first_person_weapon_rebuild(user_index, equipped_slot_index);
		}
	}
}

// @retail 0x1682af
void first_person_user_clear_unit(long user_index)
{
	first_person_user_set_unit(NONE, user_index, NONE);
}
