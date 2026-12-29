// @flags /O2 /arch:SSE /Gr
// The launch of a creature that an effect has spawned, the last step of swarm_initialize_spawn_slot
// (swarm_spawn_slot_setup.cpp).

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "swarm.h"
#include "object_datum.h"
#include "swarm_spawn_velocity.h"
#include "object_transforms.h"
#include "game_physlib_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "object_velocity_change.h"

// Turns a direction by the rotation of a matrix, without its scale. The order of the sum, up, left, forward, matches the
// original's code.
__forceinline void swarm_rotate_launch_direction(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	result->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	result->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	result->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// Launches a creature that an effect has spawned along its forward axis, at a random speed between the two limits of the
// effect's spawn slot. For an attached creature the parent's node supplies the rotation into world space.
// @retail 0x2909b0
void swarm_launch_spawned_creature(short slot_index, long object_index)
{
	s_swarm_spawn_slot *slot = &g_swarm_spawn_slots[slot_index];
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
	vector3f velocity;
	if (object->parent_index == NONE)
		velocity = object->forward;
	else
	{
		s_object_common_datum *parent = headers[object->parent_index & k_object_pool_index_mask].object;
		// The node matrices follow the parent object at a variable byte offset.
		transform4x3f *node_matrix = (transform4x3f *)((byte *)parent + parent->node_matrices_offset) + object->attached_node_index;
		swarm_rotate_launch_direction(node_matrix, &object->forward, &velocity);
	}
	real speed = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
		slot->minimum_launch_speed, slot->maximum_launch_speed);
	velocity.i *= speed;
	velocity.j *= speed;
	velocity.k *= speed;
	object_store_velocities(object_index, &velocity, NULL, false);
	physlib_object_set_velocity(object_index, &velocity, NULL, true);

	// Above a speed of 0.01 world units per second, wake the object and, if it was asleep, its parents.
	// Then request a late (post-physics) update for its topmost parent, or for the object itself if unattached.
	// The update is requested only if that object is active.
	real speed_squared = velocity.k * velocity.k;
	speed_squared += velocity.j * velocity.j;
	speed_squared += velocity.i * velocity.i;
	if (speed_squared > k_object_wake_speed_squared)
	{
		object_set_physics_at_rest(object_index, false);
		object_wake_with_parents(object_index);
		object_request_late_update(object_index);
	}
}
