// @flags /O2 /arch:SSE /Gr
/* PHYSICS_MEDIUM_MASSES.CPP: a lifecycle callback (entry 42, field_c_5) */

#include "base_definitions.h"
#include "physics_globals.h"

real g_4f93b0;
real g_4f93ac;

// Scales both medium densities at map start and stores the results for point physics.
// @retail 0x211030
void physics_initialize_medium_masses(void)
{
	g_4f93b0 = g_51e9c4->unknown8 * 118613.344f;
	g_4f93ac = g_51e9c4->unknown4 * 118613.344f;
}
