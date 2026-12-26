/* When a biped counts as airborne, how to interpolate between bounds, and queries for particle tags and enemy teams. */

#ifndef BIPED_AIRBORNE_H
#define BIPED_AIRBORNE_H

#include "base_definitions.h"

#define k_airborne_delay_seconds 0.18f
enum
{
	_biped_airborne_bit = 0,
	k_biped_airborne_flag = 1 << _biped_airborne_bit,
	/* motion_state_flags is the high byte of the rigid body flags. */
	k_biped_at_rest = 1
};

class c_particle_tag_interface;

/* An awake, unattached walker or fallen body counts as airborne when its airborne flag is set
   and its timer has reached k_airborne_delay_seconds. biped_mark_airborne skips the delay. */
bool __fastcall biped_is_airborne(long object_index);

/* Clamps the fraction from start to end to [0, 1]. For spans shorter than 0.0001, rising_step gives
   1 at or above start and 0 below. A falling step reverses those values. */
real __fastcall real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step);

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
c_particle_tag_interface *__fastcall particle_get_tag_interface(long tag_index);

/* Asks the active game engine whether two teams are enemies. False if no engine is active. */
bool __fastcall game_engine_is_opposing_team(short team, short other_team);

#endif
