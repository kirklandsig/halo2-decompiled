// @flags /O2 /arch:SSE /Gr
// Gives an object new velocities in the game and in the physics, and wakes it when it has to move.

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_velocity_change.h"
#include "object_transforms.h"
#include "game_havok_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"

// Sets the supplied velocities on the object and its movable bodies. Vehicles use only the main body.
// Marks the change for a network update if the object has a replication entity.
// A rotation lock blocks angular changes to bodies. Physics activates bodies in the world even at zero speed.
// Above 0.01 in either speed, the game wakes the object and its parents and requests a post-physics update on the
// active root.
// @retail 0xb77d0
void __stdcall object_change_velocities_and_wake(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity)
{
	object_store_velocities(object_index, linear_velocity, angular_velocity, false /* skip_update */);
	havok_object_set_velocity(object_index, (void *)linear_velocity, (void *)angular_velocity, true /* force */);
	if ((linear_velocity &&
			linear_velocity->i * linear_velocity->i + linear_velocity->j * linear_velocity->j +
			linear_velocity->k * linear_velocity->k > k_object_wake_speed_squared) ||
		(angular_velocity &&
			angular_velocity->i * angular_velocity->i + angular_velocity->j * angular_velocity->j +
			angular_velocity->k * angular_velocity->k > k_object_wake_speed_squared))
	{
		object_set_physics_at_rest(object_index, false);
		object_wake_with_parents(object_index);
		object_request_late_update(object_index);
	}
}
