/* Particle curves use age, random numbers, effect scales, view direction and game time as inputs. */

#ifndef PARTICLE_PROPERTY_INPUTS_H
#define PARTICLE_PROPERTY_INPUTS_H

#include "base_definitions.h"
#include "particle_properties.h"

struct s_particle_system_datum;
struct s_particle_location_datum;
struct s_particle_datum;

/* The inputs (e_particle_input) for one system, location and particle. The mask has a bit for each value that is up to
   date. Whoever changes one of the three clears the bits of the inputs that come from it. */
struct s_particle_input_cache
{
	real values[k_particle_input_count];
	dword mask;
	s_particle_system_datum *system;
	s_particle_location_datum *location;
	s_particle_datum const *particle;

	/* Evaluate only the requested inputs missing from the cache. */
	void particle_inputs_ensure(dword mask);
};

/* Read one e_particle_input. Unknown inputs and missing sources give zero. Effect scales
   require a system and give zero if it has no effect. */
real __fastcall particle_get_property_input(
	long input_index, s_particle_system_datum *system, s_particle_location_datum *location,
	s_particle_datum const *particle);

#endif
