// @flags /O2 /GL-
// The physics world finds contacts before it advances the bodies in each active island.
// Collision detection and integration cover the same time interval.
#include "havok_world.h"

// The deleting destructor returns the world's storage to the allocator with tag 0x2a.
// @retail 0x3110d0 deleting c_havok_world

struct s_havok_step_timing;

class c_havok_world_stepper
{
public:
	void havok_world_detect_collisions(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_simulate_step(s_havok_step_timing const *timing);
};

// The caller supplies the duration in seconds and its reciprocal. The collision pass prepares
// the input that integration uses to advance the islands.
// @retail 0x311100
void c_havok_world_stepper::havok_world_simulate_step(s_havok_step_timing const *timing)
{
	havok_world_detect_collisions(timing);
	havok_world_integrate_islands(timing);
}
