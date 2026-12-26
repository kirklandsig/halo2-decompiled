/* How the members of a flock keep away from players and from the place of a recent disturbance, such as an
   explosion or the death of a member. */

#ifndef FLOCK_AVOIDANCE_H
#define FLOCK_AVOIDANCE_H

#include "base_definitions.h"

struct s_flock_avoidance_state;
struct s_flock_avoidance_settings;
union point3f;
union vector3f;

/* Combines directions away from players and the last disturbance. The strongest force sets
   strength and scales the direction. Speed reaches the configured maximum at strength 1.
   With no force, clears direction and leaves strength and speed unchanged. */
void __fastcall flock_compute_avoidance(
	s_flock_avoidance_state const *flock, s_flock_avoidance_settings const *definition,
	point3f const *member_position, vector3f *direction, real *strength, real *speed);

#endif
