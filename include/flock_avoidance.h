/* How the members of a flock keep away from players and from the place of a recent disturbance, such as an
   explosion or the death of a member. */

#ifndef FLOCK_AVOIDANCE_H
#define FLOCK_AVOIDANCE_H

#include "base_definitions.h"

struct s_flock;
struct s_scenario_flock;
union point3f;
union vector3f;

/* Combines the directions away from players and the current disturbance.
   A positive signed_nearby_player_mask enables avoidance of all players. Bit 15 makes
   the mask negative, so the flock ignores every player but still reacts to disturbances.
   The strongest force sets strength and scales the normalized direction by strength
   times avoidance_weight. Speed stops rising at strength 1.
   With no force, clears direction and leaves strength and speed unchanged. */
void __fastcall flock_compute_avoidance(
	s_flock const *flock, s_scenario_flock const *definition,
	point3f const *member_position, vector3f *direction, real *strength, real *speed);

#endif
