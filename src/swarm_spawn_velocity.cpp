// @flags /O2 /arch:SSE /Gr
// The launch of a creature that an effect has spawned.

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

// The two speeds of a spawn slot.
struct s_swarm_spawn_speed_range
{
	byte field_0[0x40];
	real minimum_launch_speed;
	real maximum_launch_speed;
	byte field_48[8];
};

// The object fields read here. nodes_offset is the offset of the node matrices in the object.
struct s_swarm_launch_object
{
	byte field_0[0x14];
	long parent_index;
	char parent_node_index;
	byte field_19[0x70 - 0x19];
	vector3f forward;
	byte field_7c[0x116 - 0x7c];
	short nodes_offset;
};

struct s_swarm_launch_object_header
{
	byte field_0[8];
	s_swarm_launch_object *instance;
};

void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity, bool skip_update);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);

// Turns a direction by the rotation of a matrix, without its scale.
__forceinline void swarm_rotate_launch_direction(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	result->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	result->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	result->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// Gives a creature a velocity straight ahead, at a random speed between the two of its spawn slot. The
// forward vector of an object with a parent is relative to the parent's node. At a speed above 0.01 the
// object is woken.
// @retail 0x2909b0
void swarm_launch_spawned_creature(short slot_index, long object_index)
{
	s_swarm_spawn_speed_range *slot = &((s_swarm_spawn_speed_range *)g_swarm_spawn_slots)[slot_index];
	s_swarm_launch_object_header *headers = (s_swarm_launch_object_header *)g_object_headers->data;
	s_swarm_launch_object *object = headers[object_index & 0xffff].instance;
	vector3f velocity;
	if (object->parent_index == NONE)
		velocity = object->forward;
	else
	{
		s_swarm_launch_object *parent = headers[object->parent_index & 0xffff].instance;
		transform4x3f *node_matrix = (transform4x3f *)((byte *)parent + parent->nodes_offset) + object->parent_node_index;
		swarm_rotate_launch_direction(node_matrix, &object->forward, &velocity);
	}
	real speed = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, slot->minimum_launch_speed, slot->maximum_launch_speed);
	velocity.i *= speed;
	velocity.j *= speed;
	velocity.k *= speed;
	object_store_velocities(object_index, &velocity, NULL, false);
	havok_object_set_velocity(object_index, &velocity, NULL, 1);
	real speed_squared = velocity.k * velocity.k;
	speed_squared += velocity.j * velocity.j;
	speed_squared += velocity.i * velocity.i;
	if (speed_squared > 0.0001f)
	{
		object_set_physics_at_rest(object_index, false);
		object_wake_with_parents(object_index);
		object_request_late_update(object_index);
	}
}
