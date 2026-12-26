/* How particles move after they are spawned. */

#ifndef PARTICLE_MOTION_RULES_H
#define PARTICLE_MOTION_RULES_H

#include "base_definitions.h"

struct s_particle_impact;
struct s_particle_system_datum;
struct s_particle_location_datum;
union point3f;
union vector3f;
struct s_particle_motion_rules;

/* A surface material as particle_impact_set takes it. It is passed as an object to match the original's code. */
class c_particle_surface_material
{
public:
	c_particle_surface_material(short index) : m_index(index) {}
	short m_index;
};

/* Fills in an impact. The direction is made unit length first; one with no length becomes straight down. */
void __fastcall particle_impact_set(
	s_particle_impact *impact, point3f const *position, vector3f const *direction, vector3f const *normal,
	c_particle_surface_material material);

/* Applies each rule to the list of particles that starts at first, for one step. */
void __fastcall particle_apply_motion_rules(
	s_particle_motion_rules const *rules, long first, s_particle_system_datum *system,
	s_particle_location_datum const *location, real step_seconds);

#endif
