// @flags /O2 /Gr /arch:SSE
// Each creature joins its swarm with a starting position, facing and velocity based on the placement.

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
void object_placement_set_defaults(void *placement, long definition_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *placement);
void __stdcall object_request_deletion(long object_index);
void matrix4x3_from_euler_angles(real yaw, real pitch, real roll, transform4x3f *matrix);
long actor_choose_character_variant(long character_index);
void swarm_creature_initialize(s_object_ai_data *creature);
bool swarm_add_creature(long swarm_handle, long object_index);
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature);
void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine);

/* The upper limit is straight up. Double precision preserves the original rounding of the pitch range. */
static const double k_maximum_launch_pitch = 1.5707964;

__forceinline void swarm_spawn_get_world_position(s_path_node_position const *path_position, point3f *world_position)
{
	if (path_position->output_index == NONE || !path_node_point_to_world(path_position->output_index, &path_position->point, world_position))
		*world_position = path_position->point;
}

__forceinline s_object_ai_data *swarm_creature_get_ai_state(s_handler_object_view *object)
{
	s_object_ai_data *creature;
	if (!object->creature_controller_type)
		creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		creature = NULL;
	return creature;
}

// Returns the new creature's object index or NONE on failure. A creature that cannot join the swarm
// is marked for deletion. Spawn flag 0x4 uses the placement angles and takes priority over 0x2, which
// throws the creature in a random direction. With neither flag, the creature gets a random heading.
// @retail 0x28dbd0
long swarm_spawn_creature(long swarm_handle, long character_index, long object_definition_index, s_swarm_placement const *placement, bool is_first)
{
	long spawn_result = NONE; // The outer result holds the creature's object index.
	s_swarm_creature_placement const *spawn_input = (s_swarm_creature_placement const *)placement;
	s_swarm_creature_creation creation;
	object_placement_set_defaults(&creation, object_definition_index, NONE, NULL);
	swarm_spawn_get_world_position(&spawn_input->position, &creation.position);
	if (spawn_input->spawn_flags & 4)
	{
		transform4x3f spawn_result; // The placement angles determine the orientation.
		matrix4x3_from_euler_angles(spawn_input->yaw, spawn_input->pitch, 0.0f, &spawn_result);
		creation.forward = spawn_result.forward;
		creation.up = spawn_result.up;
	}
	else
	{
		real spawn_result = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -3.1415927f, 3.1415927f);
		real cosine = (real)cos(spawn_result);
		real sine = (real)sin(spawn_result);
		vector3f spawn_target; // The random heading gives the initial horizontal direction.
		vector3f_assign(&spawn_target, cosine, sine, 0.0f);
		if (spawn_input->spawn_flags & 2) // The throw has a speed of 2 to 3 and a pitch of 15 to 90 degrees.
		{
			real spawn_state = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 2.0f, 3.0f);
			real spawn_input = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.2617994f, k_maximum_launch_pitch);
			creation.forward = spawn_target; // The creature faces level as the throw pitches upward.
			vector3f pitch_axis;
			cross3f_staged(&spawn_target, g_real_math_up3d, &pitch_axis);
			sine = (real)sin(spawn_input);
			cosine = (real)cos(spawn_input);
			rotate_direction(&spawn_target, &pitch_axis, sine, cosine);
			vector3f_add_scaled((vector3f *)&creation.position, &spawn_target, 0.1f, (vector3f *)&creation.position);
			vector3f_add_scaled((vector3f *)&creation.position, g_real_math_up3d, 0.1f, (vector3f *)&creation.position);
			vector3f_scale(&spawn_target, spawn_state, &creation.linear_velocity);
		}
		else
		{
			if (!is_first)
			{
				vector3f spawn_state; // Later creatures shift by up to 0.5 in x and y.
				spawn_state.i = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -0.5f, 0.5f);
				spawn_state.j = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -0.5f, 0.5f);
				spawn_state.k = 0.0f;
				vector3f_add((vector3f *)&creation.position, &spawn_state, (vector3f *)&creation.position);
			}
			creation.forward = spawn_target;
		}
	}
	// Without a placement override, the character's least used model variants take priority.
	if (!spawn_input->model_variant)
		*(long *)((byte *)&creation + 0xc) = actor_choose_character_variant(character_index);
	else
		*(long *)((byte *)&creation + 0xc) = spawn_input->model_variant;
	// Controller type 0 stands for a swarm, with an s_object_ai_data of 0xb0 bytes in the object.
	creation.controller_type = 0;
	creation.controller_size = 0xb0;
	spawn_result = object_new_from_placement(&creation);
	if (spawn_result != NONE)
	{
		s_handler_object_view *spawn_target = handler_object_get(spawn_result);
		s_object_ai_data *spawn_state = swarm_creature_get_ai_state(spawn_target);
		if (spawn_state)
		{
			swarm_creature_initialize(spawn_state);
			if (swarm_add_creature(swarm_handle, spawn_result))
			{
				swarm_creature_reset_position(spawn_result, spawn_state);
				goto done;
			}
		}
		object_request_deletion(spawn_result);
		spawn_result = NONE;
	}
done:
	return spawn_result;
}
