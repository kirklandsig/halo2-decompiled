// @flags /O2 /GL-
// Havok (third-party physics library): the deleting destructor of an object
// given back with tag 0x2a, and an object set from a description in two
// steps.
#include "world_3101c0.h"

// Runs the world stepper collision pass before the simulation islands are integrated.
// @retail 0x3110d0 deleting c_havok_world

struct s_havok_step_timing;

class c_havok_world_stepper
{
public:
	void function_30fcb0(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_simulate_step(s_havok_step_timing const *arg_0);
};

// Runs collision detection followed by integration for the same time interval.
// @retail 0x311100
void c_havok_world_stepper::havok_world_simulate_step(s_havok_step_timing const *arg_0)
{
	function_30fcb0(arg_0);
	havok_world_integrate_islands(arg_0);
}
