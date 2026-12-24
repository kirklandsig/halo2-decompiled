// @flags /O2 /arch:SSE /Gr
// The movement of the creatures of a swarm: leaps, the orders of command scripts, alignment with the ground
// and wandering. Also the position and motion that the swarm's actor takes from its creatures.

#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include <string.h>

point3f *object_get_world_position(long object_index, point3f *result);
bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);
real vector3f_normalize_get_length(vector3f *vector);

// Finds the velocity with which a creature leaps to a point. The solver overwrites speed with the slowest
// speed that reaches the point. If the given speed was too slow, a second try is made at 0.01 above the
// slowest one, as long as that is below maximum_speed.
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
		speed += 0.01f;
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
	if (!object->creature_controller_type)
		creature = (byte *)object + object->ai_offset;
	else
		creature = NULL;
	if (*(short *)(creature + 0x2c) == 0)
	{
		if (creature[0x2b] & 1)
		{
			*forward = *(vector3f *)(creature + 0x34);
			*movement_input = *g_real_math_forward3d;
			return true;
		}
		if (creature[0x2b] & 0x40)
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

void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
vector3f *vector3f_get_up_for_forward(vector3f const *forward, vector3f *up);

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
	if (object->physics_mode == 1 && !(bool)object->is_airborne)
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

// The swarm. swarm.h has it as s_swarm.
struct s_swarm_center_view
{
	long field_0;
	long actor_index;
	point3f position;
	short creature_count;
	short field_16;
	long first_creature_index;
};

// The wander part of a character's swarm settings. The times are in seconds. A component of the wander
// direction below the threshold counts as 0.
struct s_swarm_wander_settings
{
	byte field_0[0x14];
	real strength;
	real minimum_blend_time;
	real maximum_blend_time;
	real low_alert_threshold;
	real high_alert_threshold;
};

struct s_ai_wander_state;
void *actor_get_character_swarm_settings(long actor_index);
void ai_update_wander_direction(s_ai_wander_state *state, bool planar, real magnitude,
	real minimum_time, real maximum_time, vector3f *result);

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

// Adds wandering, a horizontal direction that keeps changing, to the movement of a creature. With swarm order
// 0 (at +0x24) the creature turns to that direction and walks along it; with any other order the direction is
// added to the movement it already has. An alert state of the actor above 1 selects the high threshold.
// @retail 0x28f3b0
void swarm_creature_apply_wander(long actor_index, long object_index)
{
	s_handler_object_view *object = handler_object_get(object_index);
	if (!object->creature_controller_type)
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
				real threshold = *(short *)((byte *)actor_get(actor_index) + 0x86) <= 1 ? settings->low_alert_threshold : settings->high_alert_threshold;
				if (threshold > fabs(wander_direction.i))
					wander_direction.i = 0.0f;
				if (threshold > fabs(wander_direction.j))
					wander_direction.j = 0.0f;
				vector3f *movement_input = (vector3f *)((byte *)creature + 0x98);
				if (*(short *)((byte *)creature + 0x24) == 0)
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
struct s_actor_object_sample;
void swarm_creature_reset_position(long object_index, s_object_ai_data *creature);
void actor_sample_object_motion(long object_index, s_actor_object_sample *sample);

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
PRIVATE __forceinline void swarm_recompute_center(s_swarm_center_view *swarm)
{
	long object_index = swarm->first_creature_index;
	swarm_copy_center_point(g_real_math_origin3d, &swarm->position);
	swarm->creature_count = 0;
	while (object_index != NONE)
	{
		s_handler_object_view *object = handler_object_get(object_index);
		s_swarm_creature_motion *creature;
		if (!object->creature_controller_type)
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
// about its place and motion (0xbc bytes at +0x22c) and samples it anew from the first creature.
// @retail 0x28f8d0
void swarm_refresh_actor_motion(long swarm_handle)
{
	s_swarm_center_view *swarm = (s_swarm_center_view *)perception_get(swarm_handle);
	if (swarm->actor_index != NONE)
	{
		byte *actor = (byte *)actor_get(swarm->actor_index);
		swarm_recompute_center(swarm);
		memset(actor + 0x22c, 0, 0xbc);
		*(long *)(actor + 0x26c) = NONE;
		*(long *)(actor + 0x274) = NONE;
		*(long *)(actor + 0x28c) = NONE;
		*(bool *)(actor + 0x278) = false;
		actor_sample_object_motion(swarm->first_creature_index, (s_actor_object_sample *)(actor + 0x22c));
	}
}
