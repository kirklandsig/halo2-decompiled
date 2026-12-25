/* Airborne bipeds, team allegiances and interpolation between two bounds. */

#ifndef BIPED_AIRBORNE_H
#define BIPED_AIRBORNE_H

#include "base_definitions.h"

class c_particle_tag_interface;

#define k_airborne_delay_seconds 0.18f
enum
{
	k_biped_airborne_flag = 1
};

// Only unattached walkers and ragdolls with physics enabled can count as airborne.
bool __fastcall biped_is_airborne(long object_index);

// Return the fraction along the interval, clamped to [0, 1].
real __fastcall real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step);

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
c_particle_tag_interface *__fastcall particle_get_tag_interface(long tag_index);

/* Asks the active game engine whether two teams are enemies. False if no engine is active. */
bool __fastcall game_engine_is_opposing_team(short team, short other_team);

#endif
