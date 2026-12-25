// @flags /O2 /arch:SSE /Gr

#include "unit_record.h"
#include "globals.h"
#include "biped_death_physics.h"
#include "character_motion_and_contacts.h"
#include "biped_airborne.h"

// In ragdoll mode the counters follow the ground normal in s_biped_ragdoll_state.
struct s_fallen_biped : s_biped_record
{
	byte unknown3f0[0x3f8 - 0x3f0];
	byte grounded_ticks;
	byte contact_ticks;
};
CHECK_OFFSET(s_fallen_biped, grounded_ticks, 0x3f8);
CHECK_OFFSET(s_fallen_biped, contact_ticks, 0x3f9);
CHECK_SIZE(s_fallen_biped, 0x3fc);

// A falling body starts without ground contact. The airborne path clears
// both counters again after biped_ragdoll_reset.
// @retail 0xe5790
void biped_set_death_physics(long object_index)
{
	s_fallen_biped *biped = (s_fallen_biped *)OBJECT_DATUM_AT(object_index);

	character_physics_set_mode(&biped->physics_mode, _biped_physics_ragdoll);
	if (biped_is_airborne(object_index))
	{
		biped->contact_ticks = 0;
		biped->grounded_ticks = 0;
	}
}
