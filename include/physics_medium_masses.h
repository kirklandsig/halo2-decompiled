/* Masses used by the physics simulation for different media. */

#ifndef PHYSICS_MEDIUM_MASSES_H
#define PHYSICS_MEDIUM_MASSES_H

#include "base_definitions.h"

/* Computes both masses from the densities when a map starts. The factor is the volume in litres of a
   sphere with a radius of 3.048 m (10 feet). */
void physics_initialize_medium_masses(void);

extern real g_physics_air_unit_mass;
extern real g_physics_water_unit_mass;

#endif
