/* Supplies the inputs that the properties of particle systems vary with: ages, random numbers, the scales
   of the effect, the view and the game time. */

#ifndef PARTICLE_PROPERTY_INPUTS_H
#define PARTICLE_PROPERTY_INPUTS_H

#include "base_definitions.h"

/* Each mask bit marks a value valid for the current system, location and particle. */
struct s_particle_input_cache
{
	real values[17];
	dword mask;
	void *system;
	void *location;
	void const *particle;

	void particle_inputs_ensure(dword mask);
};

real __fastcall particle_get_property_input(
	long input_index, void *system, void *location, void const *particle);

#endif
