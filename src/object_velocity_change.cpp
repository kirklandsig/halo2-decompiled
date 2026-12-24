// @flags /O2 /arch:SSE /Gr
// Gives an object new velocities in the game and in the physics, and wakes it when it has to move.

#include "globals.h"
#include "real_math_types.h"

void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool skip_update);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);

// Sets the supplied velocities on the object and its movable physics bodies. Vehicles use only the main body.
// The physics call activates bodies in the world even at zero speed. If either supplied vector has length
// over 0.01 (squared length over 0.0001), the game also wakes the object and its parents for a late update.
// @retail 0xb77d0
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity)
{
    object_store_velocities(object_index, linear_velocity, angular_velocity, false);
    havok_object_set_velocity(object_index, (void *)linear_velocity, (void *)angular_velocity, 1);
    if ((linear_velocity && linear_velocity->i * linear_velocity->i + linear_velocity->j * linear_velocity->j + linear_velocity->k * linear_velocity->k > 0.0001f) ||
        (angular_velocity && angular_velocity->i * angular_velocity->i + angular_velocity->j * angular_velocity->j + angular_velocity->k * angular_velocity->k > 0.0001f))
    {
        object_set_physics_at_rest(object_index, false);
        object_wake_with_parents(object_index);
        object_request_late_update(object_index);
    }
}
