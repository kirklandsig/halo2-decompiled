// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

real g_actor_flight_max_pitch_sine = 0.5f;

struct s_actor_flight_settings
{
	byte field_0[0x14];
	real clearance_radius;
	byte field_18[4];
	real approach_radius;
	real turn_radius;
	byte field_24[0x20];
	real minimum_forward_distance;
	byte field_48[8];
	real base_speed_scale;
	byte field_54[0x10];
	real previous_throttle_weight;
	real reference_speed;
	real throttle_correction_gain;
};
long actor_choose_animation_mode(long arg_0);
bool actor_has_reached_waypoint(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
real actor_get_path_speed_scale(long arg_0, long arg_1, point2f const *arg_2,
	vector2f const *arg_3, vector2f const *arg_4, vector2f const *arg_5,
	vector2f const *arg_6, real arg_7, bool arg_8);
point3f *object_get_world_position(long arg_0, point3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);
real normalize2d(point2f *arg_0);
bool __stdcall actor_flight_avoid_obstacles(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, real *arg_4, real *arg_5, bool arg_6);
void actor_flight_turn_toward(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f const *arg_3, real arg_4, vector3f *arg_5);
void actor_flight_choose_facing(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f const *arg_3, vector3f *arg_4);
void __stdcall actor_get_local_movement_direction(bool arg_0, vector3f const *arg_1, vector3f const *arg_2, vector3f *arg_3);
void __stdcall actor_transform_movement_input(long arg_0, vector3f const *arg_1, vector3f *arg_2);
bool __stdcall unit_animation_blocks_new_action(long arg_0);
void object_root_read_velocities(long arg_0, vector3f *arg_1, vector3f *arg_2);
void actor_set_boost(long arg_0, bool arg_1);

PRIVATE __forceinline real actor_flight_clamp(real arg_0, real arg_1, real arg_2)
{
	return arg_1 > arg_0 ? arg_1 : arg_0 > arg_2 ? arg_2 : arg_0;
}
PRIVATE __forceinline real actor_flight_correct_throttle(real arg_0, real arg_1, s_actor_flight_settings const *arg_2)
{
	long local_0 = arg_1 < 0.0f ? -1 : 1;
	return (real)(sqrt(fabs((double)arg_1)) * local_0 * arg_2->throttle_correction_gain + arg_0);
}

/* Accumulate the alignment of the two unit vectors in k, j, i order. */
static bool vectors_closely_aligned(vector3f const *velocity, vector3f const *direction)
{
	real alignment = velocity->k * direction->k;
	alignment += velocity->j * direction->j;
	alignment += velocity->i * direction->i;
	return alignment > 0.85f;
}

// Update the steering direction and velocity for this actor.
// @retail 0x29bab0
void __stdcall actor_update_flight_movement(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f *arg_3, short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	s_actor_view *actor = actor_get(arg_0);
	s_slot_object_view *object = object_get(arg_1);
	long tag_index = object->tag_index;
	s_actor_flight_settings const *definition = (s_actor_flight_settings const *)actor_get_character_vehicle_entry(arg_0, tag_index);
	bool local_3 = false;
	actor->can_look_freely = false;
	if (!arg_8)
	{
		*(real *)((byte *)actor + 0x658) = *(real *)((byte *)actor + 0x65c);
		*(real *)((byte *)actor + 0x660) = *(real *)((byte *)actor + 0x664);
		*(vector3f *)((byte *)actor + 0x678) = *(vector3f *)((byte *)actor + 0x66c);
	}
	if (actor->vehicle_index == NONE)
		actor->animation_mode = actor_choose_animation_mode(arg_0);
	vector3f const *forward = &actor->forward;
	vector3f local_5 = *forward;
	vector3f local_6 = *g_real_math_zero_vector3d;
	vector3f local_7 = *g_real_math_zero_vector3d;
	point3f position;
	object_get_world_position(arg_1, &position);
	vector3f direction = *arg_2;
	real distance = normalize3d(&direction);
	if (!definition)
		*(bool *)((byte *)actor + 0x654) = false;
	else if (!actor->is_moving || *arg_7)
	{
		*(bool *)((byte *)actor + 0x655) = true;
		*(bool *)((byte *)actor + 0x654) = false;
		actor_flight_choose_facing(arg_0, arg_1, forward, NULL, &local_5);
	}
	else
	{
		bool local_11;
		vector3f local_13;
		if (actor_has_reached_waypoint(arg_0, arg_1, &position, distance, &local_3, &local_11, &local_13))
		{
			*(bool *)((byte *)actor + 0x655) = true;
			*(bool *)((byte *)actor + 0x654) = false;
			*arg_7 = true;
			actor_flight_choose_facing(arg_0, arg_1, forward, NULL, &local_5);
		}
		else
		{
			actor_update_path_location(arg_0);
			vector3f target;
			vector3f_add((vector3f const *)&position, arg_2, &target);
			vector2f planar_direction = *(vector2f const *)arg_2;
			real planar_distance = normalize2d((point2f *)&planar_direction);
			vector2f planar_forward = *(vector2f const *)forward;
			normalize2d((point2f *)&planar_forward);
			real perpendicular = 0.0f - planar_forward.j;
			real half_range = definition->approach_radius;
			half_range *= 0.5;
			real local_19 = 0.0f >= definition->clearance_radius ? object->bounds_radius : definition->clearance_radius;
			real local_20 = 1.0f;
			bool can_turn;
			if (*(bool *)((byte *)actor + 0x654))
			{
				can_turn = !(planar_forward.i * planar_direction.i + planar_forward.j * planar_direction.j < 0.99) &&
					(actor->can_pass_through || !(half_range > planar_distance));
			}
			else
			{
				bool on_left = arg_2->i * perpendicular + arg_2->j * planar_forward.i > 0.0f;
				real radius = definition->turn_radius;
				point2f center;
				if (on_left)
				{
					center.x = position.x + perpendicular * radius;
					center.y = position.y + planar_forward.i * radius;
				}
				else
				{
					real negative_radius = -radius;
					center.x = position.x + perpendicular * negative_radius;
					center.y = position.y + planar_forward.i * negative_radius;
				}
				vector2f to_target;
				vector2d_from_points2d(&center, (point2f const *)&target, (point2f *)&to_target);
				if (radius > sqrt(to_target.j * to_target.j + to_target.i * to_target.i))
					can_turn = actor->flight_steering_mode == 2 && actor->can_pass_through;
				else
					can_turn = actor->can_pass_through || !(half_range > planar_distance);
				if (can_turn)
				{
					can_turn = dot_product2d((vector2f const *)arg_2, &planar_forward) > 0.0f;
					if (!can_turn)
					{
						vector2f delta;
						vector2d_from_points2d(&center, (point2f const *)&target, (point2f *)&delta);
						byte same_side = delta.j * planar_forward.i + delta.i * perpendicular > 0.0f;
						if (!on_left)
							same_side = !same_side;
						can_turn = same_side;
					}
				}
			}
			local_5 = *arg_2;
			short local_22;
			real local_23;
			if (!(definition->minimum_forward_distance > planar_distance) && can_turn && !actor->has_facing_override && !*(bool *)((byte *)actor + 0x5d1))
			{
				bool local_24 = actor_flight_avoid_obstacles(arg_0, arg_1, &local_5, &local_7, &local_20, &local_23, true);
				*(bool *)((byte *)actor + 0x655) = false;
				if (!local_24)
				{
					local_22 = 3;
					*(bool *)((byte *)actor + 0x654) = true;
				}
				else
				{
					local_22 = 2;
					if (!actor->can_pass_through && definition->approach_radius > planar_distance)
					{
						real local_25 = 1.0f - MIN(1.0f, (definition->approach_radius - planar_distance) / (definition->approach_radius - half_range));
						local_5.k *= local_25;
					}
					if (vector3f_normalize_get_length(&local_5) > 0.0f && fabs((double)local_5.k) > g_actor_flight_max_pitch_sine)
					{
						real local_25 = (real)sqrt(1.0f - g_actor_flight_max_pitch_sine * g_actor_flight_max_pitch_sine);
						if (normalize2d((point2f *)&local_5) > 0.0f)
						{
							local_5.i *= local_25;
							local_5.j *= local_25;
							local_5.k = actor_flight_clamp(local_5.k, -g_actor_flight_max_pitch_sine, g_actor_flight_max_pitch_sine);
						}
					}
				}
				if (vector3f_normalize_get_length(&local_5) == 0.0f) local_5 = *forward;
			}
			else
			{
				local_22 = 3;
				*(bool *)((byte *)actor + 0x655) = false;
				*(bool *)((byte *)actor + 0x654) = true;
				if (local_19 > planar_distance) local_5 = *forward;
				actor_flight_avoid_obstacles(arg_0, arg_1, &local_5, &local_7, &local_20, &local_23, false);
			}
			real local_24 = 0.0f;
			if (local_22 == 2)
			{
				if (*(real *)((byte *)actor + 0x47c) != 0.0f)
					local_24 = *(real *)((byte *)actor + 0x47c);
				else
				{
					real local_25 = MAX(planar_distance * planar_distance, 0.001f);
					real local_26 = definition->approach_radius * 0.5f;
					local_26 = (local_26 * local_26) / local_25 * 0.5f;
					real dot = dot_product2d_stepwise(&planar_forward, &planar_direction);
					real local_27 = dot > 0.0f ? dot : 0.0f;
					local_24 = (1.0f - local_27) * 0.5f;
					local_24 *= local_26;
					local_24 *= 4.0f;
				}
				local_24 = actor_flight_clamp(local_24, 0.05f, 1.0f);
				if (!(local_24 > local_23)) local_24 = local_23;
			}
			else if (local_22 == 1) local_24 = 1.0f;
			vector3f const *up = (vector3f const *)object->up;
			vector3f local_25 = local_5;
			if (local_22 == 3)
				actor_flight_choose_facing(arg_0, arg_1, forward, &local_5, &local_5);
			else
				actor_flight_turn_toward(arg_0, arg_1, forward, &local_5, local_24, &local_5);
			*(real *)((byte *)actor + 0x668) = local_24;
			if (local_22 == 1)
			{
				*arg_6 = false;
				*(bool *)((byte *)actor + 0x654) = true;
			}
			else
			{
				real local_27 = definition->base_speed_scale;
				vector2f local_26 = *(vector2f const *)&local_25;
				normalize2d((point2f *)&local_26);
				local_27 *= actor_get_path_speed_scale(arg_0, arg_1, (point2f const *)&position, &planar_direction, &local_26,
					&planar_forward, NULL, distance, local_22 != 2);
				actor_get_local_movement_direction(true, &direction, forward, &local_6);
				if (local_22 == 2)
				{
					*(bool *)((byte *)actor + 0x654) = false;
					local_6.i = 1.0f;
					local_6.j = 0.0f;
					if (definition->approach_radius > planar_distance)
					{
						local_6.k *= MIN(1.0f, (definition->approach_radius - planar_distance) / (definition->approach_radius - half_range));
					}
					else local_6.k = 0.0f;
					*arg_6 = false;
				}
				if (local_27 > local_20) local_27 = local_20;
				vector3f_scale(&local_6, local_27, &local_6);
				if (definition->reference_speed > 0.0f)
				{
					/* The side axis is up crossed with the actor heading. */
					real side_i = up->k * forward->j;
					side_i = up->j * forward->k - side_i;
					real side_j = up->i;
					side_j *= forward->k;
					side_j = up->k * actor->forward.i - side_j;
					real side_k = up->j;
					side_k *= actor->forward.i;
					side_k = up->i * forward->j - side_k;
					vector3f side;
					vector3f_assign(&side, side_i, side_j, side_k);
					/* the velocity along the forward, side and up axes */
					vector3f frame_velocity = {
						dot3f(&object->velocity, forward),
						dot3f(&object->velocity, &side),
						dot3f(&object->velocity, up)
					};
					real inverse_time = 1.0f / definition->reference_speed;
					real forward_delta = local_6.i - inverse_time * frame_velocity.i;
					real side_delta = local_6.j - inverse_time * frame_velocity.j;
					real up_delta = local_6.k - inverse_time * frame_velocity.k;
					local_6.i = actor_flight_correct_throttle(local_6.i, forward_delta, definition);
					local_6.j = actor_flight_correct_throttle(local_6.j, side_delta, definition);
					local_6.k = actor_flight_correct_throttle(local_6.k, up_delta, definition);
				}
				local_6.i += local_7.i;
				local_6.j += local_7.j;
				local_6.k += local_7.k;
				actor_transform_movement_input(arg_1, &local_5, &local_6);
				vector3f previous;
				vector3f_scale(&local_6, 1.0f - definition->previous_throttle_weight, &local_6);
				vector3f_scale((vector3f const *)((byte *)actor + 0x678), definition->previous_throttle_weight, &previous);
				vector3f_add(&previous, &local_6, &local_6);
				local_6.i = actor_flight_clamp(local_6.i, -1.0f, 1.0f);
				local_6.j = actor_flight_clamp(local_6.j, -1.0f, 1.0f);
				local_6.k = actor_flight_clamp(local_6.k, -1.0f, 1.0f);
			}
			if (actor->can_flight_boost && actor->is_moving && !unit_animation_blocks_new_action(arg_1) && distance > 0.0f && (local_22 == 2 || local_22 == 3))
			{
				vector3f velocity;
				object_root_read_velocities(actor->unit_index, &velocity, NULL);
				if (vector3f_normalize_get_length(&velocity) > 0.0f && vectors_closely_aligned(&velocity, &direction))
					actor_set_boost(arg_0, true);
			}
			actor->flight_steering_mode = local_22;
		}
	}
	if (*arg_7 && !local_3 && actor->goal_type == 6)
		*(bool *)((byte *)actor + 0x4bc) = true;
	*(vector3f *)((byte *)actor + 0x66c) = local_6;
	*arg_4 = 0;
	*arg_3 = local_5;
	*arg_5 = local_6;
}
