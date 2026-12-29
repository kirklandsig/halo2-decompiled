// @flags /O2 /arch:SSE /Gr

// Switches a dying or dead biped to fallen-body physics.
// For a knockdown, biped_start_stun in bipeds.cpp sets this mode directly.
// The full ragdoll, a limp body of jointed parts, can start later once the body has settled.

#include "unit_record.h"
#include "globals.h"
#include "biped_death_physics.h"
#include "character_motion_and_contacts.h"
#include "biped_airborne.h"

// The ground normal's x component occupies the last four bytes of s_biped_record at 0x3ec.
// Its two remaining components precede the counters in s_biped_ragdoll_state.
struct s_fallen_biped : s_biped_record
{
	real ground_normal_y;
	real ground_normal_z;
	byte grounded_ticks;
	byte contact_ticks;
};
CHECK_OFFSET(s_fallen_biped, grounded_ticks, 0x3f8);
CHECK_OFFSET(s_fallen_biped, contact_ticks, 0x3f9);
CHECK_SIZE(s_fallen_biped, 0x3fc);

// Switches the biped to fallen-body physics. character_physics_set_mode calls biped_ragdoll_reset, which
// clears the ground and contact counters and the saved hit, even if the biped is already in that mode.
// An airborne biped clears the counters again after the mode change and any physics rebuild.
// @retail 0xe5790
void biped_set_death_physics(long object_index)
{
	s_fallen_biped *biped = (s_fallen_biped *)OBJECT_DATUM_AT(object_index);

	character_physics_set_mode(&biped->physics_mode, _biped_physics_fallen);
	if (biped_is_airborne(object_index))
	{
		biped->contact_ticks = 0;
		biped->grounded_ticks = 0;
	}
}
