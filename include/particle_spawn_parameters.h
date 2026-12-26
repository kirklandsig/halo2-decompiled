/* Gives a new particle its lifetime, rotation, position and velocity, either from the shape of its emitter
   or from a given point. */

#ifndef PARTICLE_SPAWN_PARAMETERS_H
#define PARTICLE_SPAWN_PARAMETERS_H

#include "base_definitions.h"

struct s_particle_datum;
struct s_particle_emitter_definition;
struct s_particle_system_datum;
union point3f;
union vector3f;

/* Set lifetime (at least 0.01 seconds), rotation rate in turns per second, position and velocity.
   The emitter's axes are x forward, y left and z up. The two area shapes take their half width
   and half height from the system's effect, or zero for both without an effect. */
void __fastcall particle_initialize_from_shape(
	real const *property_inputs, s_particle_datum *particle, s_particle_emitter_definition const *definition,
	s_particle_system_datum const *system);

/* Set lifetime (at least 0.01 seconds), rotation rate in turns per second and position.
   Above 0.0001 units per second, scale the supplied velocity to the defined speed.
   Otherwise copy it unchanged. */
void __fastcall particle_initialize_at_point(
	s_particle_emitter_definition const *definition, s_particle_datum *particle,
	point3f const *position, real const *property_inputs, vector3f const *velocity);

#endif
