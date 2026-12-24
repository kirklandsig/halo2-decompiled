// @flags /O2 /arch:SSE /Gr
/* PHYSICS_MEDIUM_MASSES.CPP: a lifecycle callback (entry 42, field_c_5) */

#include "base_definitions.h"
#include "physics_globals.h"

real g_physics_air_unit_mass;
real g_physics_water_unit_mass;

// Scales both medium densities at map start and stores the results for point physics.
// @retail 0x211030
void physics_initialize_medium_masses(void)
{
	g_physics_air_unit_mass = g_physics_globals->air_density * 118613.344f;
	g_physics_water_unit_mass = g_physics_globals->water_density * 118613.344f;
}
