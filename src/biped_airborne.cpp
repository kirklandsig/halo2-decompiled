// @flags /O2 /Ob1 /arch:SSE /Gr

// Tests for sustained loss of ground contact.

#include "biped_airborne.h"
#include "unit_record.h"
#include "globals.h"
#include "x87_round.h"

// Tests whether an unattached walker or fallen body (_biped_physics_ragdoll) that is not at rest
// has been airborne long enough.
// The movement tick counts consecutive ticks without support. On a forced launch, biped_mark_airborne
// sets the counter directly to the threshold.
// @retail 0xe4050
bool biped_is_airborne(long object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	return !TEST_FIELD_BIT(biped->motion_state_flags & k_motion_at_rest) &&
		TEST_FIELD_BIT(biped->biped_flags_low & k_biped_airborne_flag) &&
		biped->airborne_ticks >= real_to_long(g_game_time_globals->ticks_per_second * k_airborne_delay_seconds) &&
		(biped->physics_mode == _biped_physics_walking || biped->physics_mode == _biped_physics_ragdoll) &&
		biped->parent_index == NONE;
}
