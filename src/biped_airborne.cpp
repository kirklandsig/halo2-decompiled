// @flags /O2 /Ob1 /arch:SSE /Gr

// Tests for sustained loss of ground contact. Also supplies the clamped interpolation,
// particle tag lookup and team hostility tests used by other subsystems.

#include <math.h>
#include "biped_airborne.h"
#include "unit_record.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "effects.h"
#include "x87_round.h"

// Tests whether an unattached walker or ragdoll with active physics has been airborne long enough.
// The movement tick counts consecutive ticks without support. On a forced launch, biped_mark_airborne
// sets the counter directly to the threshold.
// @retail 0xe4050
bool biped_is_airborne(long object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	return !TEST_FIELD_BIT(biped->motion_state_flags & k_motion_at_rest) &&
		TEST_FIELD_BIT(biped->biped_flags_low & k_biped_airborne_flag) &&
		*(char *)&biped->airborne_ticks >= real_to_long(g_game_time_globals->ticks_per_second * k_airborne_delay_seconds) &&
		(biped->physics_mode == _biped_physics_walking || biped->physics_mode == _biped_physics_ragdoll) &&
		biped->parent_index == NONE;
}

// The inline declaration supplies a copy here. Calls stay out of line to match the original's code.
inline __declspec(noinline) real real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step);

// Returns the fraction of the way from start to end at which sample lies, clamped to the unit interval.
// For nearly equal endpoints, a rising step returns one at or above start and a falling step strictly below it.
// @retail 0x12aff0
real real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step)
{
	real fraction;
	if (!(k_minimum_interpolation_range > fabs(start - end)))
		fraction = (sample - start) / (end - start);
	else
		fraction = (start > sample) == rising_step ? 0.0f : 1.0f;
	if (fraction < 0.0f)
		fraction = 0.0f;
	else if (fraction > 1.0f)
		fraction = 1.0f;
	return fraction;
}

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
// @retail 0x137bd0
c_particle_tag_interface *particle_get_tag_interface(long tag_index)
{
	return particle_object_for_tag(tag_index);
}

// Asks the active game engine whether two teams are enemies. False if no engine is active.
// @retail 0x15e020
bool game_engine_is_opposing_team(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
		result = engine->teams_are_hostile(team, other_team);
	return result;
}
