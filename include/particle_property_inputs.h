/* Supplies the inputs that the properties of particle systems vary with: ages, random numbers, the scales
   of the effect, the view and the game time. */

#ifndef PARTICLE_PROPERTY_INPUTS_H
#define PARTICLE_PROPERTY_INPUTS_H

#include "base_definitions.h"

real __fastcall particle_get_property_input(
	long input_index, void *system, void *location, void const *particle);

#endif
