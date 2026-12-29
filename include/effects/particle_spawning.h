/* Makes new particles, at a given point or from the shape of an emitter, together with the particle
   systems that are attached to each particle. The caller supplies a cache for the system and location
   with the shared inputs (k_particle_inputs_shared) ready. Both functions fill in the new particle's inputs. */

#ifndef PARTICLE_SPAWNING_H
#define PARTICLE_SPAWNING_H

#include "base_definitions.h"

struct s_particle_location_datum;
struct s_particle_input_cache;
struct s_particle_system_datum;
union point3f;
union vector3f;
struct s_particle_emitter_definition;
struct s_particle_emitter_datum;

/* Emit one particle from the first emitter, creating the emitter if needed. The emitter sets
   the speed unless the supplied velocity is nearly zero. A full emitter or particle pool can
   prevent the birth. */
void __fastcall particle_location_emit_particle(
	s_particle_location_datum *location, s_particle_input_cache *inputs,
	s_particle_system_datum *system, point3f const *position, vector3f const *velocity);

/* Makes one particle from the emitter's shape and creates the systems that are attached to it. A hidden source effect
   or a full particle pool prevents the birth. position_scale scales the particle's offset from the emitter.
   step_fraction (0 to 1) is the fraction of step_time seconds before birth. It sets the initial age, both in world
   space and in emitter space, and in world space also the birth point along the emitter's path. In emitter space the
   particle moves for the remaining fraction of the step. */
void __fastcall particle_emitter_spawn_from_shape(
	s_particle_system_datum *emitting_system, s_particle_emitter_definition const *spawn_definition,
	dword packed_color, real step_fraction, real step_time, real position_scale,
	s_particle_emitter_datum *emitter, s_particle_input_cache *inputs);

#endif
