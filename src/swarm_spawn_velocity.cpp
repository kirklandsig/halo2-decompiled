#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
// @flags /O2 /arch:SSE /Gr

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_swarm_spawn_slots;

struct s_swarm_spawn_speed_range
{
	byte field_0[0x40];
	real field_40;
	real field_44;
	byte field_48[8];
};

struct s_swarm_launch_object
{
	byte field_0[0x14];
	long field_14;
	char field_18;
	byte field_19[0x70 - 0x19];
	vector3f field_70;
	byte field_7c[0x116 - 0x7c];
	short field_116;
};

struct s_swarm_launch_object_header
{
	byte field_0[8];
	s_swarm_launch_object *field_8;
};

void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity, bool skip_update);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);

__forceinline void swarm_rotate_launch_direction(transform4x3f const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	real local_0 = arg_1->i;
	real local_1 = arg_1->j;
	real local_2 = arg_1->k;
	arg_2->i = arg_0->up.i * local_2 + arg_0->left.i * local_1 + arg_0->forward.i * local_0;
	arg_2->j = arg_0->up.j * local_2 + arg_0->left.j * local_1 + arg_0->forward.j * local_0;
	arg_2->k = arg_0->up.k * local_2 + arg_0->left.k * local_1 + arg_0->forward.k * local_0;
}

// Sets the launch velocity on the object and its physics bodies and wakes it if the speed exceeds 0.01.
// @retail 0x2909b0
void swarm_launch_spawned_creature(short arg_0, long arg_1)
{
	s_swarm_spawn_speed_range *local_0 = &((s_swarm_spawn_speed_range *)g_swarm_spawn_slots)[arg_0];
	s_swarm_launch_object_header *local_1 = (s_swarm_launch_object_header *)g_object_headers->data;
	s_swarm_launch_object *local_2 = local_1[arg_1 & 0xffff].field_8;
	vector3f local_3;
	if (local_2->field_14 == NONE)
		local_3 = local_2->field_70;
	else
	{
		s_swarm_launch_object *local_4 = local_1[local_2->field_14 & 0xffff].field_8;
		transform4x3f *local_5 = (transform4x3f *)((byte *)local_4 + local_4->field_116) + local_2->field_18;
		swarm_rotate_launch_direction(local_5, &local_2->field_70, &local_3);
	}
	real local_6 = random_real_between(&g_random_seeds->unknown0, NULL, 0, local_0->field_40, local_0->field_44);
	local_3.i *= local_6;
	local_3.j *= local_6;
	local_3.k *= local_6;
	object_store_velocities(arg_1, &local_3, NULL, false);
	havok_object_set_velocity(arg_1, &local_3, NULL, 1);
	real local_7 = local_3.k * local_3.k;
	local_7 += local_3.j * local_3.j;
	local_7 += local_3.i * local_3.i;
	if (local_7 > 0.0001f)
	{
		object_set_physics_at_rest(arg_1, false);
		object_wake_with_parents(arg_1);
		object_request_late_update(arg_1);
	}
}
