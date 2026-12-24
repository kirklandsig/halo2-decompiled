// @flags /O2 /Gr /arch:SSE
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include "globals.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"

struct s_swarm_creature_placement
{
	long field_0;
	s_path_node_position position;
	real yaw;
	real pitch;
	long spawn_flags;
	byte field_20[0x10];
	long model_variant;
};

struct s_swarm_creature_creation
{
	byte field_0[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte field_4c[0x68];
	word controller_type;
	word controller_size;
	byte field_b8[0xc4 - 0xb8];
};

struct s_effect_owner;
struct s_object_ai_data;
struct s_swarm_placement;
void object_placement_set_defaults(void *arg_0, long arg_1, long arg_2, s_effect_owner const *arg_3);
long __stdcall object_new_from_placement(void *arg_0);
void __stdcall object_request_deletion(long arg_0);
void matrix4x3_from_euler_angles(real arg_0, real arg_1, real arg_2, transform4x3f *arg_3);
long actor_choose_character_variant(long arg_0);
void swarm_creature_initialize(s_object_ai_data *arg_0);
bool swarm_add_creature(long arg_0, long arg_1);
void swarm_creature_reset_position(long arg_0, s_object_ai_data *arg_1);
void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/biped_lunge_and_ragdoll.cpp */

/* the steepest launch pitch, a quarter turn. Kept in double precision: retail folds the pitch range (upper minus
   lower bound, the constant at 0x45e5b8) from this value before it is rounded, so a real literal gives the
   neighbouring value. */
static const double k_maximum_launch_pitch = 1.5707964;

__forceinline void swarm_spawn_get_world_position(s_path_node_position const *arg_0, point3f *arg_1)
{
	if (arg_0->output_index == NONE || !path_node_point_to_world(arg_0->output_index, &arg_0->point, arg_1))
		*arg_1 = arg_0->point;
}

__forceinline s_object_ai_data *swarm_creature_get_ai_state(s_handler_object_view *arg_0)
{
	s_object_ai_data *local_1;
	if (!arg_0->creature_controller_type)
		local_1 = (s_object_ai_data *)((byte *)arg_0 + arg_0->ai_offset);
	else
		local_1 = NULL;
	return local_1;
}

// Creates a creature with the chosen facing or launch velocity and deletes it if it cannot join the swarm.
// @retail 0x28dbd0
long swarm_spawn_creature(long arg_0, long arg_1, long arg_2, s_swarm_placement const *arg_3, bool arg_4)
{
	long local_1 = NONE;
	s_swarm_creature_placement const *local_4 = (s_swarm_creature_placement const *)arg_3;
	s_swarm_creature_creation local_0;
	object_placement_set_defaults(&local_0, arg_2, NONE, NULL);
	swarm_spawn_get_world_position(&local_4->position, &local_0.position);
	if (local_4->spawn_flags & 4)
	{
		transform4x3f local_1;
		matrix4x3_from_euler_angles(local_4->yaw, local_4->pitch, 0.0f, &local_1);
		local_0.forward = local_1.forward;
		local_0.up = local_1.up;
	}
	else
	{
		real local_1 = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -3.1415927f, 3.1415927f);
		real cosine = (real)cos(local_1);
		real sine = (real)sin(local_1);
		vector3f local_2;
		vector3f_assign(&local_2, cosine, sine, 0.0f);
		if (local_4->spawn_flags & 2)
		{
			real local_3 = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 2.0f, 3.0f);
			real local_4 = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.2617994f, k_maximum_launch_pitch);
			local_0.forward = local_2;
			vector3f local_5;
			cross3f_staged(&local_2, g_real_math_up3d, &local_5);
			sine = (real)sin(local_4);
			cosine = (real)cos(local_4);
			rotate_direction(&local_2, &local_5, sine, cosine);
			vector3f_add_scaled((vector3f *)&local_0.position, &local_2, 0.1f, (vector3f *)&local_0.position);
			vector3f_add_scaled((vector3f *)&local_0.position, g_real_math_up3d, 0.1f, (vector3f *)&local_0.position);
			vector3f_scale(&local_2, local_3, &local_0.linear_velocity);
		}
		else
		{
			if (!arg_4)
			{
				vector3f local_3;
				local_3.i = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -0.5f, 0.5f);
				local_3.j = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -0.5f, 0.5f);
				local_3.k = 0.0f;
				vector3f_add((vector3f *)&local_0.position, &local_3, (vector3f *)&local_0.position);
			}
			local_0.forward = local_2;
		}
	}
	if (!local_4->model_variant)
		*(long *)((byte *)&local_0 + 0xc) = actor_choose_character_variant(arg_1);
	else
		*(long *)((byte *)&local_0 + 0xc) = local_4->model_variant;
	local_0.controller_type = 0;
	local_0.controller_size = 0xb0;
	local_1 = object_new_from_placement(&local_0);
	if (local_1 != NONE)
	{
		s_handler_object_view *local_2 = handler_object_get(local_1);
		s_object_ai_data *local_3 = swarm_creature_get_ai_state(local_2);
		if (local_3)
		{
			swarm_creature_initialize(local_3);
			if (swarm_add_creature(arg_0, local_1))
			{
				swarm_creature_reset_position(local_1, local_3);
				goto local_6;
			}
		}
		object_request_deletion(local_1);
		local_1 = NONE;
	}
local_6:
	return local_1;
}
