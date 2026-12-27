// @flags /O2 /GL-
// The physics world finds contacts before it advances the bodies in each active island, a group
// of bodies that it simulates together. Collision detection and integration cover the same time
// interval.
#include "havok_world.h"
#include "havok_world_step.h"

// Destroys a c_havok_world and, when deleting, returns its storage to the allocator with
// k_havok_world_allocation_tag (0x2a).
// @retail 0x3110d0 deleting c_havok_world

// Advances the physics world by detecting collisions and then integrating the islands.
// The collision pass prepares the input for integration. The game normally supplies one tick
// in seconds and its reciprocal. During teardown, havok_objects_detach_all supplies a final short step.
// @retail 0x311100
void c_havok_world_stepper::havok_world_simulate_step(s_havok_step_timing const *timing)
{
	havok_world_detect_collisions(timing);
	havok_world_integrate_islands(timing);
}
