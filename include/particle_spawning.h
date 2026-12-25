/* Makes new particles, at a given point or from the shape of an emitter, together with the particle
   systems that are attached to each particle. */

#ifndef PARTICLE_SPAWNING_H
#define PARTICLE_SPAWNING_H

#include "base_definitions.h"

struct s_particle_location_emitters;
struct s_particle_spawn_inputs;
struct s_particle_system_datum;
union point3f;
union vector3f;
struct s_particle_spawn_definition;
struct s_particle_spawn_frame;

/* Creates the location's first emitter if needed and emits one particle from it. */
void __fastcall particle_location_emit_particle(
	s_particle_location_emitters *location, s_particle_spawn_inputs *values,
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Makes a particle from the shape of an emitter, unless the system's effect is hidden. step_fraction is
   the fraction of the step before emission, from 0 to 1. */
void __fastcall particle_emitter_spawn_from_shape(
	s_particle_system_datum *emitting_system, s_particle_spawn_definition const *spawn_definition,
	dword packed_color, real step_fraction, real step_time, real position_scale,
	s_particle_spawn_frame *emitter, s_particle_spawn_inputs *inputs);

#endif
