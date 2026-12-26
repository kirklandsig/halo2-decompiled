// @flags /O2 /arch:SSE /Gr
/* The masses of air and water that physics_move_point (physics_point_motion.cpp) adds to the mass of a moving
   point. */

#include "base_definitions.h"
#include "physics_globals.h"
#include "physics_medium_masses.h"

#define k_unit_sphere_volume_litres 118613.344f

/* the mass of air and of water for a radius of 1; physics_move_point multiplies it by the cube of the
   radius */
real g_physics_air_unit_mass;
real g_physics_water_unit_mass;

// Computes both masses from the densities when a map starts. The factor is the volume in litres of a sphere
// with a radius of 3.048 m (10 feet).
// @retail 0x211030
void physics_initialize_medium_masses(void)
{
	g_physics_air_unit_mass = g_physics_globals->air_density * k_unit_sphere_volume_litres;
	g_physics_water_unit_mass = g_physics_globals->water_density * k_unit_sphere_volume_litres;
}
