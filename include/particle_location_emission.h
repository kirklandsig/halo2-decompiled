/* The update of a particle location, a place in the world where a particle system emits: its fade by
   distance, and the emitters it needs. */

#ifndef PARTICLE_LOCATION_EMISSION_H
#define PARTICLE_LOCATION_EMISSION_H

#include "base_definitions.h"

struct s_particle_location_datum;
struct s_particle_system_datum;
struct transform4x3f;

/* Moves the location, works out how visible it is at its distance and updates its emitters. input_values are those of an
   s_particle_input_cache. */
void __fastcall particle_location_update_emitters(
	s_particle_location_datum *location, bool for_first_person, real time_step,
	s_particle_system_datum *particle_system, real *input_values, transform4x3f const *source_transform);

#endif
