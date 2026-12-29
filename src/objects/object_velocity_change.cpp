// @flags /O2 /arch:SSE /Gr
// Gives an object new velocities in the game and in the physics, and wakes it when it has to move.

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_velocity_change.h"
#include "object_transforms.h"
#include "game_physlib_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"

// Sets the supplied velocities on the object and its movable bodies. Vehicles use only the main body.
// NULL leaves that velocity unchanged. The host marks the supplied velocities for a network update if it owns
// the object's replication entity, the record that keeps other machines up to date.
// A rotation lock blocks angular changes to bodies. Physics activates bodies in the world even at zero speed.
// A supplied speed above 0.01 world units per second or 0.01 radians per second wakes a sleeping object
// and its parents. Above that threshold the game also requests an update after physics for the active root.
// The root is the topmost parent or the object itself if unattached.
// @retail 0xb77d0
void __stdcall object_change_velocities_and_wake(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity)
{
	object_store_velocities(object_index, linear_velocity, angular_velocity, false /* skip_update */);
	physlib_object_set_velocity(object_index, (void *)linear_velocity, (void *)angular_velocity, true /* force */);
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
