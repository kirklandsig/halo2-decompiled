// @flags /O2 /arch:SSE /Gr
// How swarm creatures leap, follow scripts, stand on slopes and wander, and how their actor follows their motion.
// Start with swarm_creature_update_steering in swarm_creature_steering.cpp. It calls the functions
// here that aim leaps, follow script orders and align creatures with the ground.
// swarm_update then calls swarm_creature_apply_wander.
// Each swarm creature stores its movement and orders at ai_offset within its object.
// For the actor, start with swarm_refresh_actor_motion. It averages the creatures' positions
// for the swarm center and samples the first creature for the actor's position and motion.

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include "vector_products.h"
#include <string.h>
#include "swarm_creature_motion.h"
#include "simulation_entity_create.h"
#include "projectiles.h"
#include "vector_magnitudes.h"
#include "object_attachment.h"
#include "vector_angle_and_perpendicular.h"
#include "character_tag_accessors.h"
#include "scenario_flocks.h"
#include "swarm.h"
#include "actor_unit_management.h"
#include "value_limits.h"

enum
{
	k_swarm_wander_low_alert_limit = 1,
	k_actor_motion_cache_size = offsetof(s_actor_view, last_vehicle_index) - offsetof(s_actor_view, head_position)
};

#define k_swarm_launch_speed_margin 0.01f

// Finds the velocity with which a creature leaps from where it is to the target and returns true if there is one.
// On failure, leaves launch_velocity untouched. speed is the speed to try first. For a ballistic arc, the solver
// writes the least speed that reaches the target into speed. Straight aim leaves speed unchanged.
// If the first attempt fails and the least speed is positive and below maximum_speed, tries again just above it,
// which can exceed maximum_speed.
// @retail 0x2900b0
bool swarm_creature_solve_launch_velocity(long object_index, point3f const *target_position, real speed, real maximum_speed,
	vector3f *launch_velocity)
{
	point3f position;
	vector3f direction;
	real launch_speed;
	object_get_world_position(object_index, &position);
	bool is_solved = projectile_solve_ballistic_arc(speed, 1.0f, &position, target_position, &speed, NULL, NULL, false,
		&direction, &launch_speed, NULL, NULL, NULL, NULL);
	if (!is_solved && speed > 0.0f && maximum_speed > speed)
	{
		speed += k_swarm_launch_speed_margin;
		is_solved = projectile_solve_ballistic_arc(speed, 1.0f, &position, target_position, &speed, NULL, NULL, false,
			&direction, &launch_speed, NULL, NULL, NULL, NULL);
	}
	if (is_solved)
	{
		launch_velocity->i = direction.i * launch_speed;
		launch_velocity->j = direction.j * launch_speed;
		launch_velocity->k = direction.k * launch_speed;
	}
	return is_solved;
}

// Finds where a running command script sends the creature: gives the facing and full forward movement, and returns
// true. A command script gives an actor orders from the level. The creature follows a direction or approaches a point.
// Without a usable order, clears movement_input, leaves forward unchanged and returns false.
// Requires a swarm-controlled creature.
// The volatile result matches the original's code.
// @retail 0x28f290
bool swarm_creature_get_script_movement(long object_index, vector3f *forward, vector3f *movement_input)
{
	volatile bool result = false;
	s_object_controller_view *object = object_controller_view_get(object_index);
	s_object_ai_data *creature;
	// Only swarm-controlled creatures carry a script order here.
	if (!object->controller_type)
		creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
	else
		creature = NULL;
	if (creature->order.order_result == _script_order_ongoing)
	{
		if (creature->order.action_flags & k_cs_action_move_direction)
		{
			*forward = creature->order.direction;
			*movement_input = *g_real_math_forward3d;
			return true;
		}
		if (creature->order.action_flags & k_cs_action_swarm_go_to)
		{
			point3f position;
			vector3f point_direction;
			object_get_world_position(object_index, &position);
			path_point_vector_from_world(&position, &creature->order.swarm_destination, &point_direction);
			if (vector3f_normalize_get_length(&point_direction) > 0.0f)
			{
				*forward = point_direction;
				*movement_input = *g_real_math_forward3d;
				return true;
			}
		}
	}
	*movement_input = *g_real_math_zero_vector3d;
	return result;
}

// The object fields that tell whether a creature stands on the ground. swarm_creature_steering.cpp has a view
// of its own with more of them.
struct s_swarm_creature_physics
{
	byte unknown00[0x12c];
	word : 5;
	word is_airborne : 1;
	word : 10;
	byte unknown12e[0x4e];
	byte physics_mode;
	byte unknown17d[0x73];
	vector3f ground_normal;
};

CHECK_OFFSET(s_swarm_creature_physics, physics_mode, 0x17c);
CHECK_OFFSET(s_swarm_creature_physics, ground_normal, 0x1f0);

// Makes the creature's facing and up direction fit the ground. Projects the facing onto the ground and uses the
// ground normal as up. Falls back to the object's axes if the projection fails. For a creature that is in the air
// or not in walking mode, up follows from the forward direction.
// @retail 0x28e600
void swarm_creature_align_facing(long object_index, s_object_ai_data *creature)
{
	s_swarm_creature_physics *object = (s_swarm_creature_physics *)object_get(object_index);
	if (object->physics_mode == _character_physics_walking && !(bool)object->is_airborne)
	{
		vector3f const *new_up = &object->ground_normal;
		creature->up = *new_up;
		vector3f left;
		cross3f_staged(&creature->up, &creature->forward, &left);
		if (vector3f_normalize_get_length(&left) > 0.0f)
		{
			vector3f *forward = &creature->forward;
			cross3f_staged(&left, &creature->up, forward);
			if (vector3f_normalize_get_length(forward) != 0.0f)
				return;
		}
		object_get_facing_in_world(object_index, &creature->forward, &creature->up);
	}
	else
		vector3f_get_up_for_forward(&creature->forward, &creature->up);
}

// Scales a wander direction in place. The scale comes first for i and j and last for k to match the original's code.
__forceinline void swarm_scale_wander_vector(vector3f *vector, real scale)
{
	vector->i = scale * vector->i;
	vector->j = scale * vector->j;
	vector->k = vector->k * scale;
}

// Limits each component of the movement to -1 to 1.
PRIVATE __forceinline void swarm_clamp_movement_input(vector3f *movement_input)
{
	movement_input->i = PIN(movement_input->i, -1.0f, 1.0f);
	movement_input->j = PIN(movement_input->j, -1.0f, 1.0f);
	movement_input->k = PIN(movement_input->k, -1.0f, 1.0f);
}

CHECK_LAYOUT(offsetof(s_object_ai_data, wander_elapsed) - offsetof(s_object_ai_data, wander_duration) ==
	offsetof(s_ai_wander_state, elapsed));
CHECK_LAYOUT(offsetof(s_object_ai_data, wander_current) - offsetof(s_object_ai_data, wander_duration) ==
	offsetof(s_ai_wander_state, current));
CHECK_LAYOUT(offsetof(s_object_ai_data, wander_previous) - offsetof(s_object_ai_data, wander_duration) ==
	offsetof(s_ai_wander_state, previous));

// Adds wandering to the creature's movement. On the gather order, a nonzero wander direction
// replaces the facing and sets forward throttle to wander_strength, even when the creature
// is returning to the gathering point. Other orders add the scaled direction to the current throttle.
// @retail 0x28f3b0
void swarm_creature_apply_wander(long actor_index, long object_index)
{
	s_object_controller_view *object = object_controller_view_get(object_index);
	if (!object->controller_type)
	{
		s_object_ai_data *creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		if (creature)
		{
			s_character_swarm_settings *settings =
				(s_character_swarm_settings *)actor_get_character_swarm_settings(actor_index);
			if (settings)
			{
				vector3f wander_direction = *g_real_math_zero_vector3d;
				// The four wander fields from wander_duration on are an s_ai_wander_state.
				ai_update_wander_direction((s_ai_wander_state *)&creature->wander_duration, true, 1.0f,
					settings->minimum_blend_time, settings->maximum_blend_time, &wander_direction);

				// Suppress small changes on each horizontal axis according to alertness.
				real threshold = actor_get(actor_index)->alert_state <= k_swarm_wander_low_alert_limit ?
					settings->low_alert_threshold : settings->high_alert_threshold;
				if (threshold > fabs(wander_direction.i))
					wander_direction.i = 0.0f;
				if (threshold > fabs(wander_direction.j))
					wander_direction.j = 0.0f;
				vector3f *movement_input = &creature->throttle;
				if (creature->steering_order == _swarm_order_gather)
				{
					real magnitude = vector3f_normalize_get_length(&wander_direction);
					if (magnitude > 0.0f)
					{
						creature->forward = wander_direction;
						swarm_creature_align_facing(object_index, creature);
						movement_input->i = settings->wander_strength;
						movement_input->j = 0.0f;
						movement_input->k = 0.0f;
					}
				}
				else
				{
					swarm_scale_wander_vector(&wander_direction, settings->wander_strength);
					vector3f_add(movement_input, &wander_direction, movement_input);
				}
				swarm_clamp_movement_input(movement_input);
			}
		}
	}
}

// Adds a creature's position to the sum of all. The order of the terms matches the original's code.
__forceinline void swarm_add_creature_position(point3f const *sum, point3f const *position, point3f *result)
{
	result->x = sum->x + position->x;
	result->y = position->y + sum->y;
	result->z = position->z + sum->z;
}

// Divides the sum of the positions by their number, given as scale, 1 divided by it.
__forceinline void swarm_scale_position_sum(point3f *sum, real const &scale)
{
	sum->x *= scale;
	sum->y *= scale;
	sum->z *= scale;
}

// Copies a point to the swarm's position.
PRIVATE __forceinline void swarm_copy_center_point(point3f const *source, point3f *destination)
{
	*destination = *source;
}

// Counts the creatures of a swarm, refreshes their positions and makes the average of these the position of
// the swarm. An empty swarm is at the origin.
PRIVATE __forceinline void swarm_recompute_center(s_swarm *swarm)
{
	long object_index = swarm->first_creature_index;
	swarm_copy_center_point(g_real_math_origin3d, &swarm->position);
	swarm->creature_count = 0;
	while (object_index != NONE)
	{
		s_object_controller_view *object = object_controller_view_get(object_index);
		s_object_ai_data *creature;
		if (!object->controller_type)
			creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		else
			creature = NULL;
		swarm_creature_reset_position(object_index, creature);
		swarm_add_creature_position(&swarm->position, &creature->position, &swarm->position);
		swarm->creature_count++;
		object_index = creature->next_creature_index;
	}
	if (swarm->creature_count > 0)
	{
		real inverse_count = 1.0f / swarm->creature_count;
		swarm_scale_position_sum(&swarm->position, inverse_count);
	}
}

// Recounts the swarm's creatures, averages their positions and takes the actor's motion from the first creature.
// Clears the actor's cached motion, vehicle information, aim, combat strength, vitality, recent damage
// and player weight. Only the five fields of the motion sample come from the first creature.
// Does nothing without an actor. A swarm with an actor must have a first creature to sample.
// @retail 0x28f8d0
void swarm_refresh_actor_motion(long swarm_handle)
{
	s_swarm *swarm = swarm_get(swarm_handle);
	if (swarm->actor_index != NONE)
	{
		s_actor_view *actor = actor_get(swarm->actor_index);
		swarm_recompute_center(swarm);
		// The previous vehicle and seat survive the refresh.
		// The sample starts at head_position. Its five fields are the sight point, position,
		// facing, location and velocity, in that order in s_actor_view.
		memset(&actor->head_position, 0, k_actor_motion_cache_size);
		actor->vehicle_index = NONE;
		actor->weapon_holder_index = NONE;
		actor->path_location.sector_index = NONE;
		actor->has_cached_location = false;
		actor_sample_object_motion(swarm->first_creature_index, (s_actor_perception_origin *)&actor->head_position);
	}
}
