// Checks the sweep distance of a sphere in one tick. Interpolation uses its saved angular velocity.
// It moves the sphere to a fraction of the tick. The fraction 1.0f is the end of the tick.

#include "../../../src/physics_library/dynamics/physlib_sphere_solver_results.cpp"
#include "check.h"
#include "body_step.h"

static void port_turn(c_physlib_sphere_motion *motion, unsigned long const *speed)
{
	memcpy(&motion->saved_angular, speed, 3 * sizeof(real));
	motion->c_physlib_sphere_motion::interpolate(1.0f, port_seconds_per_step);
}

/* The sphere multiplies angular speed by radius first. The other tests multiply radius by time first. */
static unsigned long const port_sphere_steps[][5] =
{
	{ 0xbd98ea60, 0xbed55260, 0x3e1578c8, 0x3f6caf8a, 0xbb271d2a },
	{ 0x3ebd9fa4, 0xbe996e64, 0xbe912cfc, 0x3f161610, 0x3c110002 },
	{ 0xbf7959dc, 0xbead4588, 0x3e3a0190, 0xbe7650f8, 0xbc71138d },
	{ 0xbf177dee, 0x3eda9f90, 0x3eefe604, 0x3f35f158, 0xbc99e481 },
	{ 0x3f2aaec4, 0x3d2609a0, 0x3f2aa66e, 0x3e911f20, 0x3c841599 },
	{ 0xbe87a5c4, 0xbf63a5ce, 0xbda34ea0, 0xbe95b988, 0xbc07ef68 }
};

static void port_test(void) { port_check_steps(port_sphere_steps, port_turn); }
