/* Applies the motion rules of an emitter to its particles in each step. A rule is gravity and drag, collisions,
   flocking (steering by the nearest particle, the emitting location and obstacles) or wind.
   particle_impact_set fills the record of a birth or of a hit on a surface. */

#ifndef PARTICLE_MOTION_RULES_H
#define PARTICLE_MOTION_RULES_H

#include "base_definitions.h"

struct s_particle_impact;
struct s_particle_system_datum;
struct s_particle_location_datum;
union point3f;
union vector3f;
struct s_particle_motion_rules;

/* A 16-bit global surface material index, passed as an object to match the original's code. Unlike
   c_surface_material_index in impacts.h, this accepts a short index (such as the birth material in
   particle_spawning.cpp) by implicit conversion. */
class c_particle_surface_material
{
public:
	c_particle_surface_material(short index) : m_index(index) {}
	short m_index; /* NONE when no surface material is known. */
};

/* Store the impact with a unit direction. A direction shorter than 0.0001 becomes straight down.
   Copy the surface normal unchanged. */
void __fastcall particle_impact_set(
	s_particle_impact *impact, point3f const *position, vector3f const *direction, vector3f const *normal,
	c_particle_surface_material material);

/* Apply each rule in tag order to the whole chain starting at first_particle_index.
   Flocking uses location as its center and steers even dead or resting particles.
   All rules leave the location out of their property inputs. */
void __fastcall particle_apply_motion_rules(
	s_particle_motion_rules const *rules, long first_particle_index, s_particle_system_datum *system,
	s_particle_location_datum const *location, real step_seconds);

#endif
