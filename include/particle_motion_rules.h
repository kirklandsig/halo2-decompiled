/* How particles move after they are spawned. */

#ifndef PARTICLE_MOTION_RULES_H
#define PARTICLE_MOTION_RULES_H

#include "base_definitions.h"

struct s_placement;
union point3f;
union vector3f;
class c_placement_value;
struct s_particle_motion_rules;

/* Fills in a placement. The direction is made unit length first; one with no length becomes straight down. */
void __fastcall placement_set(
	s_placement *placement, point3f const *position, vector3f const *direction, vector3f const *up,
	c_placement_value value);

void __fastcall particle_apply_motion_rules(
	s_particle_motion_rules const *group, long first, void *system, void const *location, real step_seconds);

#endif
