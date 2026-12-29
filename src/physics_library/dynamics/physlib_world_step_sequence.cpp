// @flags /O2 /GL-
// The physics world finds contacts before it advances the bodies in each active island, a group
// of bodies that it simulates together. Collision detection and integration cover the same time
// interval.
#include "physlib_world.h"
#include "physlib_world_step.h"

// Destroys a c_physlib_world and, when deleting, returns its storage to the allocator with
// k_physlib_world_allocation_tag (0x2a).
// @retail 0x3110d0 deleting c_physlib_world

// Advances the physics world by detecting collisions and then integrating the islands.
// The collision pass prepares the input for integration. The game normally supplies one tick
// in seconds and its reciprocal. During teardown, physlib_objects_detach_all supplies a final short step.
// @retail 0x311100
void c_physlib_world_stepper::physlib_world_simulate_step(s_physlib_step_timing const *timing)
{
	physlib_world_detect_collisions(timing);
	physlib_world_integrate_islands(timing);
}
