// @flags /O2 /arch:SSE /Gr
// The movement of the creatures of a swarm: leaps, the orders of command scripts, alignment with the ground
// and wandering. Also the position and motion that the swarm's actor takes from its creatures.

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include <string.h>
#include "swarm_creature_motion.h"
#include "simulation_entity_create.h"
#include "projectiles.h"
#include "render_light_setup.h"
#include "object_attachment.h"
#include "vector_angle_and_perpendicular.h"
#include "character_tag_accessors.h"
#include "scenario_flocks.h"
#include "swarm.h"
#include "actor_unit_management.h"

enum
{
	_script_order_running = 0,
	_character_physics_walking = 1,
	_swarm_order_gather = 0,
	k_swarm_wander_low_alert_limit = 1,
	k_actor_motion_cache_size = 0xbc
};

#define k_swarm_launch_speed_margin 0.01f
#define k_script_action_move_direction_flag 1
#define k_script_action_move_to_point_flag 0x40

// Finds the velocity for a leap to the target. If the first attempt fails and the minimum speed is
// positive and below maximum_speed, it retries at the minimum plus 0.01. The retry can exceed the limit.
// @retail 0x2900b0
bool swarm_creature_solve_launch_velocity(long object_index, point3f const *target_position, real speed, real maximum_speed, vector3f *launch_velocity)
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

// Gives the movement that a command script asks of the creature: straight on along a direction (action flag
// 0x1) or to a point (0x40), as long as the order goes on (its result at +0x2c is 0). Without either it stops
// the creature and returns false. The volatile result matches the original's code.
// @retail 0x28f290
bool swarm_creature_get_script_movement(long object_index, vector3f *forward, vector3f *movement_input)
{
	volatile bool result = false;
	s_handler_object_view *object = handler_object_get(object_index);
	byte *creature;
	if (!object->unit_flags)
		creature = (byte *)object + object->ai_offset;
	else
		creature = NULL;
	if (*(short *)(creature + 0x2c) == _script_order_running)
	{
		if (creature[0x2b] & k_script_action_move_direction_flag)
		{
			*forward = *(vector3f *)(creature + 0x34);
			*movement_input = *g_real_math_forward3d;
			return true;
		}
		if (creature[0x2b] & k_script_action_move_to_point_flag)
		{
			point3f position;
			vector3f point_direction;
			object_get_world_position(object_index, &position);
			path_point_vector_from_world(&position, (s_path_node_position const *)(creature + 0x30), &point_direction);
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

// The swarm data of a creature. swarm.h has it as s_object_ai_data.
struct s_swarm_creature_motion
{
	byte field_0[0xc];
	long next_creature_index;
	long field_10;
	point3f position;
	long field_20;
	byte field_24[0x5c];
	vector3f forward;
	vector3f up;
};

// The object fields that tell whether a creature stands on the ground.
struct s_swarm_creature_physics
{
	byte field_0[0x12c];
	word field_12c : 5;
	word is_airborne : 1;
	word field_12c_6 : 10;
	byte field_12e[0x4e];
	byte physics_mode;
	byte field_17d[0x73];
	vector3f ground_normal;
};

// The cross product a x b. All of it is computed before out is written, so out may be an input.
__forceinline void swarm_orientation_cross_product(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;
	out->i = i;
	out->j = j;
	out->k = k;
}

// Makes the forward and up vectors of a creature fit together. On the ground, up is the normal of the ground
// and forward is turned into its plane; if that fails, both come from the object. Otherwise up follows from
// forward.
// @retail 0x28e600
void swarm_creature_align_facing(long object_index, s_swarm_creature_motion *creature)
{
	s_swarm_creature_physics *object = (s_swarm_creature_physics *)object_get(object_index);
	if (object->physics_mode == _character_physics_walking && !(bool)object->is_airborne)
	{
		vector3f const *new_up = &object->ground_normal;
		creature->up = *new_up;
		vector3f left;
		swarm_orientation_cross_product(&creature->up, &creature->forward, &left);
		if (vector3f_normalize_get_length(&left) > 0.0f)
		{
			vector3f *forward = &creature->forward;
			swarm_orientation_cross_product(&left, &creature->up, forward);
			if (vector3f_normalize_get_length(forward) != 0.0f)
				return;
		}
		object_get_facing_in_world(object_index, &creature->forward, &creature->up);
	}
	else
		vector3f_get_up_for_forward(&creature->forward, &creature->up);
}

// Wander blend times are in seconds. Horizontal components whose absolute value falls below the
// selected threshold are set to zero.
struct s_swarm_wander_settings
{
	byte field_0[0x14];
	real strength;
	real minimum_blend_time;
	real maximum_blend_time;
	real low_alert_threshold;
	real high_alert_threshold;
};

__forceinline real real_clamp_signed_unit(real const &value)
{
	return value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
}

__forceinline void swarm_scale_wander_vector(vector3f *vector, real scale)
{
	vector->i = scale * vector->i;
	vector->j = scale * vector->j;
	vector->k = vector->k * scale;
}

__forceinline void swarm_add_wander_movement(vector3f const *movement, vector3f const *wander, vector3f *result)
{
	result->i = movement->i + wander->i;
	result->j = movement->j + wander->j;
	result->k = movement->k + wander->k;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

PRIVATE __forceinline void swarm_clamp_movement_input(vector3f *movement_input)
{
	movement_input->i = PIN(movement_input->i, -1.0f, 1.0f);
	movement_input->j = PIN(movement_input->j, -1.0f, 1.0f);
	movement_input->k = PIN(movement_input->k, -1.0f, 1.0f);
}

// Adds wandering, a horizontal direction that keeps changing, to the movement of a creature. While
// gathering (order 0 at +0x24) the creature turns to that direction and walks along it; with any other
// order the direction is added to the movement it already has. Alert states above 1 select the high threshold.
// @retail 0x28f3b0
void swarm_creature_apply_wander(long actor_index, long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
	if (!object->unit_flags)
	{
		s_swarm_creature_motion *creature = (s_swarm_creature_motion *)((byte *)object + object->ai_offset);
		if (creature)
		{
			s_swarm_wander_settings *settings = (s_swarm_wander_settings *)actor_get_character_swarm_settings(actor_index);
			if (settings)
			{
				vector3f wander_direction = *g_real_math_zero_vector3d;
				ai_update_wander_direction((s_ai_wander_state *)((byte *)creature + 0x64), true, 1.0f,
					settings->minimum_blend_time, settings->maximum_blend_time, &wander_direction);
				real threshold = actor_get(actor_index)->alert_state <= k_swarm_wander_low_alert_limit ? settings->low_alert_threshold : settings->high_alert_threshold;
				if (threshold > fabs(wander_direction.i))
					wander_direction.i = 0.0f;
				if (threshold > fabs(wander_direction.j))
					wander_direction.j = 0.0f;
				vector3f *movement_input = &((s_object_ai_data *)creature)->throttle;
				if (*(short *)((byte *)creature + 0x24) == _swarm_order_gather)
				{
					real magnitude = vector3f_normalize_get_length(&wander_direction);
					if (magnitude > 0.0f)
					{
						creature->forward = wander_direction;
						swarm_creature_align_facing(object_index, creature);
						movement_input->i = settings->strength;
						movement_input->j = 0.0f;
						movement_input->k = 0.0f;
					}
				}
				else
				{
					swarm_scale_wander_vector(&wander_direction, settings->strength);
					swarm_add_wander_movement(movement_input, &wander_direction, movement_input);
				}
				swarm_clamp_movement_input(movement_input);
			}
		}
	}
}

struct s_object_ai_data;

// The order of the terms matches the original's code.
__forceinline void swarm_add_creature_position(point3f const *sum, point3f const *position, point3f *result)
{
	result->x = sum->x + position->x;
	result->y = position->y + sum->y;
	result->z = position->z + sum->z;
}

__forceinline void swarm_scale_position_sum(point3f *sum, real const &scale)
{
	sum->x *= scale;
	sum->y *= scale;
	sum->z *= scale;
}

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
		s_handler_object_view *object = handler_object_get(object_index);
		s_swarm_creature_motion *creature;
		if (!object->unit_flags)
			creature = (s_swarm_creature_motion *)((byte *)object + object->ai_offset);
		else
			creature = NULL;
		swarm_creature_reset_position(object_index, (s_object_ai_data *)creature);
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

// Recounts the creatures of a swarm and averages their positions. Then clears what the swarm's actor caches
// about its place and motion and samples it anew from the first creature.
// @retail 0x28f8d0
void swarm_refresh_actor_motion(long swarm_handle)
{
	s_swarm *swarm = swarm_get(swarm_handle);
	if (swarm->actor_index != NONE)
	{
		s_actor_view *actor = actor_get(swarm->actor_index);
		swarm_recompute_center(swarm);
		memset(&actor->head_position, 0, k_actor_motion_cache_size);
		actor->vehicle_index = NONE;
		actor->weapon_holder_index = NONE;
		actor->path_location.sector_index = NONE;
		actor->has_cached_location = false;
		actor_sample_object_motion(swarm->first_creature_index, (s_actor_object_sample *)&actor->head_position);
	}
}
