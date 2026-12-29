/* The mass of air or water displaced by a sphere with a radius of one world unit. */

#ifndef PHYSICS_MEDIUM_MASSES_H
#define PHYSICS_MEDIUM_MASSES_H

#include "base_definitions.h"

extern real g_physics_air_unit_mass;
extern real g_physics_water_unit_mass;

/* Computes both masses from the densities when a map starts. One world unit is 3.048 meters.
   Each mass is the density relative to water times the sphere's volume in liters.
   The point simulation adds the surrounding medium's unit mass to the point's own
   and multiplies the sum by the cube of the point's radius. */
void physics_initialize_medium_masses(void);

#endif
