// @flags /O2 /Gr /arch:SSE
// Steers one swarm creature as it gathers, attacks, keeps its distance, takes a body,
// scatters or follows a command script. Start at swarm_creature_update_steering.
// Each time swarm_update runs, it calls this function for every creature in the swarm.
// The actor controls the swarm as a group. A prop is the AI's record of an object or swarm.
// The creature's goal_prop_ref identifies the actor's reference to a body it can take.
// The leap solver writes a vector into pending_velocity, stored as a point with the same three components.
// The orders come from swarm_behaviors.cpp and actor_behavior_command_script.cpp. Neither gives
// _swarm_order_gather. It is the zero that remains when actor_run_behavior_tick clears the actor's orders
// for an actor that can update and no behavior sets another.

#include "string_handles.h"
#include "ai_object_iterators.h"
#include "globals.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "swarm_creature_steering.h"
#include "character_tag_accessors.h"
#include "swarm.h"
#include "vector_magnitudes.h"
#include "swarm_creature_motion.h"
#include "game_time_conversion.h"
#include "creature_object_type.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "swarm_body_attachment.h"

// Distances are in world units and speeds in world units per second.
#define k_swarm_gather_start_distance_squared 9.0f
#define k_swarm_gather_stop_distance_squared 1.0f
#define k_swarm_leap_facing_cosine 0.95f
#define k_swarm_leap_speed 0.9f
#define k_swarm_leap_maximum_speed 2.7f
#define k_swarm_leap_cooldown_minimum_seconds 1.0f
#define k_swarm_leap_cooldown_maximum_seconds 3.0f
#define k_swarm_detach_delay_seconds 1.0f
#define k_swarm_body_attach_distance 0.2f
#define k_swarm_ground_normal_alignment_limit 0.99f
#define k_cosine_45_degrees 0.70710677f
#define k_swarm_scatter_ramp_maximum_seconds 5.0f
#define k_swarm_scatter_push_duration_seconds 3.0f
#define k_swarm_scatter_push_weight 2.0f

// swarm_creature_update_steering reads three records through short views of its own, to match the original's code.

// The fields of s_actor_view that say which swarm the actor drives and what it wants the creatures to do. The order
// and the type of its target are signed here.
struct s_swarm_actor_orders
{
	byte unknown000[0x1c];
	long swarm_index;
	byte unknown020[0x4a4 - 0x20];
	char swarm_order_type;
	char swarm_target_type;
	byte unknown4a6[2];
	long swarm_target_index;
	byte unknown4ac[0x888 - 0x4ac];
};
CHECK_SIZE(s_swarm_actor_orders, sizeof(s_actor_view));
CHECK_OFFSET(s_swarm_actor_orders, swarm_index, offsetof(s_actor_view, swarm_index));
CHECK_OFFSET(s_swarm_actor_orders, swarm_order_type, offsetof(s_actor_view, swarm_order_type));
CHECK_OFFSET(s_swarm_actor_orders, swarm_target_type, offsetof(s_actor_view, swarm_target_type));
CHECK_OFFSET(s_swarm_actor_orders, swarm_target_index, offsetof(s_actor_view, swarm_target_index));

// The fields of the creature's object: what it is attached to, how it stands and whether a swarm controls it.
struct s_swarm_steering_object
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x70 - 0x18];
	vector3f forward;
	vector3f up;
	byte unknown088[0x12c - 0x88];
	word : 5;
	word is_airborne : 1;
	word : 10;
	byte unknown12e[0x134 - 0x12e];
	dword controller_type;  // zero for a swarm
	byte unknown138[0x13a - 0x138];
	short ai_offset;
	byte unknown13c[0x17c - 0x13c];
	byte physics_mode;
	byte unknown17d[0x1f0 - 0x17d];
	vector3f ground_normal;
};
CHECK_OFFSET(s_swarm_steering_object, controller_type, offsetof(s_creature_datum, controller_type));
CHECK_OFFSET(s_swarm_steering_object, physics_mode, offsetof(s_creature_datum, mode));
CHECK_OFFSET(s_swarm_steering_object, ground_normal, 0x1f0);

// The part of s_character_swarm_settings for scattering and holding back.
struct s_swarm_steering_distances
{
	byte unknown00[4];
	real scatter_distance;
	real scatter_duration_seconds;
	real minimum_hold_distance;
	real maximum_hold_distance;
};
CHECK_OFFSET(s_swarm_steering_distances, scatter_distance, offsetof(s_character_swarm_settings, scatter_distance));
CHECK_OFFSET(s_swarm_steering_distances, scatter_duration_seconds,
	offsetof(s_character_swarm_settings, scatter_duration_seconds));
CHECK_OFFSET(s_swarm_steering_distances, minimum_hold_distance,
	offsetof(s_character_swarm_settings, minimum_hold_distance));
CHECK_OFFSET(s_swarm_steering_distances, maximum_hold_distance,
	offsetof(s_character_swarm_settings, maximum_hold_distance));

// The unit vector straight back, for creatures that back off.
vector3f *g_real_math_backward3d = (vector3f *)&g_matrix4x3_negative_identity.forward;

// Writes the vector from the second point to the first into displacement.
__forceinline void swarm_get_displacement(point3f const *to, point3f const *from, vector3f *displacement)
{
	displacement->i = to->x - from->x;
	displacement->j = to->y - from->y;
	displacement->k = to->z - from->z;
}

// Turns the order of the swarm's actor into the facing, the movement and the leaps of one creature. A creature that
// is attached to something follows _swarm_order_attached instead, and one sent to a body _swarm_order_claim_body.
// @retail 0x28e770
void __stdcall swarm_creature_update_steering(long actor_index, long object_index)
{
	s_swarm_actor_orders *actor = &((s_swarm_actor_orders *)g_actors->data)[actor_index & k_record_pool_index_mask];
	s_swarm_steering_object *object = (s_swarm_steering_object *)object_controller_view_get(object_index);
	s_swarm_steering_distances *settings = (s_swarm_steering_distances *)actor_get_character_swarm_settings(actor_index);
	if (!object->controller_type)
	{
		s_object_ai_data *creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		if (creature && settings)
		{
			s_swarm *swarm = swarm_get(actor->swarm_index);
			swarm_creature_update_leap_cooldown(object_index, creature);
			short order = actor->swarm_order_type;
			short order_target_type = actor->swarm_target_type;
			long order_target_index = actor->swarm_target_index;
			if (creature->flags & k_swarm_creature_attached_flag)
			{
				order = _swarm_order_attached;
				order_target_type = _swarm_target_type_object;
				order_target_index = object->parent_index;
			}
			else if (creature->goal_prop_ref != NONE)
			{
				order = _swarm_order_claim_body;
				order_target_type = _swarm_target_type_prop;
				order_target_index = creature->goal_prop_ref;
			}
			point3f target_position;
			vector3f direction;
			long target_object_index;
			vector3f target_aim_point;
			// In an attack, run toward the target's position but aim at its sight point, head or bounds center.
			bool has_target = swarm_target_get_location(order_target_index, order_target_type,
				&target_object_index, &target_position, &target_aim_point);

			vector3f *object_forward = &object->forward;
			creature->forward = *object_forward;
			creature->up = object->up;
			creature->throttle = *g_real_math_zero_vector3d;
			if (order != creature->steering_order)
				creature->steering_order_ticks = 0;
			else
				creature->steering_order_ticks++;
			vector3f target_direction;
			s_object_marker marker;
			switch (order)
			{
			case _swarm_order_gather:
			{
				// Save the swarm center if no gathering point is set. Return from more than 3 units
				// away until less than 1 unit away. Wandering can still change the movement afterward.
				if (!swarm->gather_position_valid)
				{
					swarm->gather_position = swarm->position;
					swarm->gather_position_valid = true;
				}
				real gather_offset_x = swarm->gather_position.x - creature->position.x;
				real gather_offset_y = swarm->gather_position.y - creature->position.y;
				real gather_offset_z = swarm->gather_position.z - creature->position.z;
				real gather_distance_squared = gather_offset_z * gather_offset_z +
					gather_offset_y * gather_offset_y + gather_offset_x * gather_offset_x;
				if (creature->is_gathering || gather_distance_squared > k_swarm_gather_start_distance_squared)
				{
					if (gather_distance_squared < k_swarm_gather_stop_distance_squared)
						creature->is_gathering = false;
					else
					{
						vector3f goal_direction;
						swarm_get_displacement(&swarm->gather_position, &creature->position, &goal_direction);
						if (vector3f_normalize_get_length(&goal_direction) > 0.0f)
						{
							creature->forward = goal_direction;
							creature->throttle = *g_real_math_forward3d;
						}
						creature->is_gathering = true;
					}
				}
				break;
			}
			case _swarm_order_attack:
			case _swarm_order_alternate_attack:
				// Run at the target and try a leap when facing within about 18 degrees of it.
				// Hold distance during the 1 to 3 second cooldown, which counts down only on the
				// ground with no leap pending.
				if (has_target)
				{
					swarm_get_displacement(&target_position, &creature->position, &target_direction);
					real target_distance = vector3f_normalize_get_length(&target_direction);
					if (target_distance > 0.0f && !creature->velocity_pending && !(bool)object->is_airborne)
					{
						if (creature->leap_cooldown_ticks > 0)
							goto hold_distance;
						creature->forward = target_direction;
						creature->throttle = *g_real_math_forward3d;
						if (dot3f(&creature->forward, object_forward) > k_swarm_leap_facing_cosine)
						{
							if (swarm_creature_solve_launch_velocity(object_index, &target_aim_point.xyz,
								k_swarm_leap_speed, k_swarm_leap_maximum_speed, (vector3f *)&creature->pending_velocity))
							{
								real jump_delay = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
									k_swarm_leap_cooldown_minimum_seconds, k_swarm_leap_cooldown_maximum_seconds);
								creature->velocity_pending = true;
								creature->leap_cooldown_ticks = (short)game_time_seconds_to_ticks(jump_delay);
							}
						}
					}
				}
				break;
			case _swarm_order_hold_distance:
			hold_distance:
				// Approach when too far away, back off when too close and otherwise just face the target.
				// Clear the forward component of each stored wander direction if it opposes the movement.
				// The later wander pass can still add movement.
				if (has_target)
				{
					swarm_get_displacement(&target_position, &creature->position, &target_direction);
					real distance_to_target = vector3f_normalize_get_length(&target_direction);
					if (distance_to_target > 0.0f)
					{
						creature->forward = target_direction;
						if (distance_to_target > settings->maximum_hold_distance)
						{
							creature->throttle = *g_real_math_forward3d;
							if (creature->wander_current.i < 0.0f)
								creature->wander_current.i = 0.0f;
							if (creature->wander_previous.x < 0.0f)
								creature->wander_previous.x = 0.0f;
						}
						else if (distance_to_target < settings->minimum_hold_distance)
						{
							creature->throttle = *g_real_math_backward3d;
							if (creature->wander_current.i > 0.0f)
								creature->wander_current.i = 0.0f;
							if (creature->wander_previous.x > 0.0f)
								creature->wander_previous.x = 0.0f;
						}
					}
				}
				break;
			case _swarm_order_attached:
				// Detach after more than a second with the attached order if no animation request is active.
				// Try to leap one unit horizontally away from the parent.
				if (!creature_is_playing_request(object_index) &&
					(real)creature->steering_order_ticks * g_game_time_globals->seconds_per_tick > k_swarm_detach_delay_seconds)
				{
					object_detach_from_parent(object_index);
					if (has_target)
					{
						point3f placed_point;
						object_get_world_position(object_index, &placed_point);
						vector3f offset;
						swarm_get_displacement(&placed_point, &target_position, &offset);
						offset.k = 0.0f;
						if (vector3f_normalize_get_length(&offset) > 0.0f)
						{
							// Vector addition treats the two world points as offsets from the origin.
							vector3f_add((vector3f const *)&placed_point, &offset, (vector3f *)&target_position);
							if (swarm_creature_solve_launch_velocity(object_index, &target_position,
								k_swarm_leap_speed, k_swarm_leap_maximum_speed, (vector3f *)&creature->pending_velocity))
								creature->velocity_pending = true;
						}
					}
				}
				break;
			case _swarm_order_claim_body:
				// Approach the chosen body marker. Give up if it is missing.
				// At distances in [0.0001, 0.2), try to attach before testing the ground.
				// From farther away, a grounded walker gives up if the direction to the marker points
				// almost straight into the ground, or almost straight out of it on slopes under 45 degrees.
				if (has_target)
				{
					short marker_count = 0;
					// Side 0 is the body's first marker and side 1 the second, as the actor chose.
					switch (creature->body_marker_side)
					{
					case 0:
						marker_count = object_find_markers(target_object_index, _marker_revival_hold_0, &marker, 1, false);
						break;
					case 1:
						marker_count = object_find_markers(target_object_index, _marker_revival_hold_1, &marker, 1, false);
						break;
					}
					if (marker_count > 0)
					{
						point3f placed_point;
						object_get_world_position(object_index, &placed_point);
						swarm_get_displacement(&marker.matrix.position, &placed_point, &direction);
						real marker_distance = vector3f_normalize_get_length(&direction);
						if (!(marker_distance > 0.0f))
							break;
						creature->forward = direction;
						creature->throttle = *g_real_math_forward3d;
						if (marker_distance < k_swarm_body_attach_distance)
						{
							swarm_creature_attach_to_body(object_index, &marker, &direction, target_object_index);
							break;
						}
						if (object->physics_mode != _character_physics_walking || (bool)object->is_airborne)
							break;
						vector3f const *ground_normal = &object->ground_normal;
						real normal_alignment = dot3f(ground_normal, &direction);
						if (!(normal_alignment < -k_swarm_ground_normal_alignment_limit ||
							(ground_normal->k > k_cosine_45_degrees &&
								normal_alignment > k_swarm_ground_normal_alignment_limit)))
							break;
					}
					// Clear the creature's assignment only. The prop still carries its claim flag.
					creature->goal_prop_ref = NONE;
				}
				break;
			case _swarm_order_scatter:
				// Run from the target up to scatter_distance, then face it with zero throttle before wander.
				// The push away from the swarm center shrinks to zero over 3 seconds and then becomes a pull,
				// which grows until second 5.
				if (has_target)
				{
					// Here target_direction points away from the target.
					swarm_get_displacement(&creature->position, &target_position, &target_direction);
					real distance_from_target = vector3f_normalize_get_length(&target_direction);
					if (distance_from_target > 0.0f)
					{
						if (distance_from_target < settings->scatter_distance)
						{
							creature->forward = target_direction;
							creature->throttle = *g_real_math_forward3d;
							swarm_get_displacement(&creature->position, &swarm->position, &direction);
							if (vector3f_normalize_get_length(&direction) > 0.0f)
							{
								real scatter_seconds = (real)creature->steering_order_ticks * g_game_time_globals->seconds_per_tick;
								scatter_seconds = scatter_seconds < 0.0f ? 0.0f :
									scatter_seconds > k_swarm_scatter_ramp_maximum_seconds ?
									k_swarm_scatter_ramp_maximum_seconds : scatter_seconds;
								vector3f contribution;
								vector3f_scale(&direction,
									(1.0f - scatter_seconds * (1.0f / k_swarm_scatter_push_duration_seconds)) *
									k_swarm_scatter_push_weight, &contribution);
								vector3f_add(&creature->forward, &contribution, &creature->forward);
								if (vector3f_normalize_get_length(&creature->forward) == 0.0f)
									creature->forward = target_direction;
							}
						}
						else
						{
							vector3f_scale(&target_direction, -1.0f, &creature->forward);
							creature->throttle = *g_real_math_zero_vector3d;
						}
					}
				}
				break;
			case _swarm_order_command_script:
				swarm_creature_get_script_movement(object_index, &creature->forward, &creature->throttle);
				break;
			}
			creature->steering_order = order;
			if (order != _swarm_order_gather)
				swarm->gather_position_valid = false;
			swarm_creature_align_facing(object_index, creature);
		}
	}
}
