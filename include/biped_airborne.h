/* Airborne bipeds, team allegiances and interpolation between two bounds. */

#ifndef BIPED_AIRBORNE_H
#define BIPED_AIRBORNE_H

#include "base_definitions.h"

class c_particle_tag_interface;

/* An unattached walker or ragdoll (mode 1 or 3) needs active physics, the airborne flag and at least 0.18
   seconds rounded to ticks on its counter. biped_mark_airborne can set that count immediately. */
bool __fastcall biped_is_airborne(long object_index);

/* Returns where c lies between a (0) and b (1), clamped to that range. */
real __fastcall real_inverse_lerp_clamped(real a, real b, real c, bool flag);

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
c_particle_tag_interface *__fastcall particle_get_tag_interface(long tag_index);

/* Asks the active game engine whether two teams are enemies. False if no engine is active. */
bool __fastcall game_engine_is_opposing_team(short a, short b);

#endif
