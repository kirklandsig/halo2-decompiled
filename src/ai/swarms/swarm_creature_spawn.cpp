// @flags /O2 /Gr /arch:SSE
// Each creature joins its swarm with a starting position, facing and velocity based on the placement.

#include "object_placement_data.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include "globals.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "swarm_creature_spawn.h"
#include "swarm_placement.h"
#include "path_node_bindings.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_deletion.h"
#include "matrix4x3.h"
#include "actor_unit_management.h"
#include "swarm.h"
#include "swarm_add_creature.h"
#include "biped_lunge_and_ragdoll.h"

struct s_effect_owner;
struct s_object_ai_data;

#define k_swarm_half_turn_radians 3.1415927f
#define k_swarm_throw_minimum_speed 2.0f
#define k_swarm_throw_maximum_speed 3.0f
#define k_swarm_throw_minimum_pitch 0.2617994f
#define k_swarm_throw_position_offset 0.1f
#define k_swarm_spawn_spread_offset 0.5f

/* The upper limit is straight up. Double precision preserves the original rounding of the pitch range. */
static const double k_maximum_launch_pitch = 1.5707964;

// Finds the spawn point in world coordinates. A missing or invalid binding leaves the point as stored.
__forceinline void swarm_spawn_get_world_position(s_path_node_position const *path_position, point3f *world_position)
{
	if (path_position->binding_index == NONE || !path_node_point_to_world(path_position->binding_index, &path_position->point, world_position))
		*world_position = path_position->point;
}

// Returns the AI data at the offset in the creature record, or null for a nonzero controller type.
__forceinline s_object_ai_data *swarm_creature_get_ai_state(s_object_controller_view *object)
{
	s_object_ai_data *creature;
	if (!object->controller_type)
		creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		creature = NULL;
	return creature;
}

// Creates a creature and adds it to the swarm. Returns its object index or NONE on failure.
// A creature that cannot join is marked for deletion. The angle flag takes priority over the throw
// flag, which launches the creature upward at 15 to 90 degrees. With neither flag, the creature
// gets a random heading and, unless is_first is set, a random horizontal offset.
// @retail 0x28dbd0
long swarm_spawn_creature(long swarm_handle, long character_index, long object_definition_index, s_swarm_placement const *placement, bool is_first)
{
	long object_index = NONE;
	// The second placement pointer matches the original's code.
	s_swarm_placement const *creature_placement = placement;
	s_object_placement_data creation;
	object_placement_set_defaults(&creation, object_definition_index, NONE, NULL);
	swarm_spawn_get_world_position(&creature_placement->position, &creation.position);
	if (creature_placement->flags & k_swarm_spawn_use_angles_flag)
	{
		transform4x3f orientation;
		matrix4x3_from_euler_angles(creature_placement->yaw, creature_placement->pitch, 0.0f, &orientation);
		creation.forward = orientation.forward;
		creation.up = orientation.up;
	}
	else
	{
		real heading = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -k_swarm_half_turn_radians, k_swarm_half_turn_radians);
		real cosine = (real)cos(heading);
		real sine = (real)sin(heading);
		vector3f direction;
		vector3f_assign(&direction, cosine, sine, 0.0f);
		if (creature_placement->flags & k_swarm_spawn_throw_flag)
		{
			real launch_speed = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, k_swarm_throw_minimum_speed, k_swarm_throw_maximum_speed);
			real launch_pitch = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, k_swarm_throw_minimum_pitch, k_maximum_launch_pitch);
			creation.forward = direction; // The creature faces level as the throw pitches upward.
			vector3f pitch_axis;
			cross3f_staged(&direction, g_real_math_up3d, &pitch_axis);
			sine = (real)sin(launch_pitch);
			cosine = (real)cos(launch_pitch);
			rotate_direction(&direction, &pitch_axis, sine, cosine);
			vector3f_add_scaled((vector3f *)&creation.position, &direction, k_swarm_throw_position_offset, (vector3f *)&creation.position);
			vector3f_add_scaled((vector3f *)&creation.position, g_real_math_up3d, k_swarm_throw_position_offset, (vector3f *)&creation.position);
			vector3f_scale(&direction, launch_speed, &creation.linear_velocity);
		}
		else
		{
			if (!is_first)
			{
				vector3f position_offset;
				position_offset.i = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -k_swarm_spawn_spread_offset, k_swarm_spawn_spread_offset);
				position_offset.j = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -k_swarm_spawn_spread_offset, k_swarm_spawn_spread_offset);
				position_offset.k = 0.0f;
				vector3f_add((vector3f *)&creation.position, &position_offset, (vector3f *)&creation.position);
			}
			creation.forward = direction;
		}
	}

	// Without an override, choose among the variants least used by actors of this character with units.
	if (!creature_placement->variant)
		creation.model_variant_override = actor_choose_character_variant(character_index);
	else
		creation.model_variant_override = creature_placement->variant;
	creation.controller_type = _creature_controller_swarm;
	creation.controller_size = sizeof(s_object_ai_data);
	object_index = object_new_from_placement(&creation);
	if (object_index != NONE)
	{
		s_object_controller_view *object = object_controller_view_get(object_index);
		s_object_ai_data *creature = swarm_creature_get_ai_state(object);
		if (creature)
		{
			swarm_creature_initialize(creature);
			if (swarm_add_creature(swarm_handle, object_index))
			{
				swarm_creature_reset_position(object_index, creature);
				goto done;
			}
		}
		object_request_deletion(object_index);
		object_index = NONE;
	}
done:
	return object_index;
}
