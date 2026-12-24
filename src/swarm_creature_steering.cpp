// @flags /O2 /Gr /arch:SSE
// The steering of one creature of a swarm: how it gathers, attacks, keeps its distance, takes a body,
// scatters or follows a command script.

#include "ai_object_iterators.h"
#include "globals.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"

// The actor that drives a swarm: its swarm (group_index) and what it wants the creatures to do.
struct s_swarm_actor_orders
{
	byte field_0[0x1c];
	long group_index;
	byte field_20[0x4a4 - 0x20];
	char steering_order;
	char target_type;
	byte field_4a6[2];
	long target_index;
	byte field_4ac[0x888 - 0x4ac];
};

// The swarm. swarm.h has it as s_swarm.
struct s_swarm_gather_state
{
	byte field_0[8];
	point3f position;
	byte field_14[0x10];
	point3f gather_position;
	bool has_gather_position;
	byte field_31[3];
};

// The swarm data of a creature. swarm.h has it as s_object_ai_data. Bit 0x1 of the attachment flags is set
// while the creature has a parent; prop_ref_index is the body that it is sent to.
struct s_swarm_creature_motion
{
	word attachment_flags;
	byte field_2[0x12];
	point3f position;
	long field_20;
	short steering_order;
	short movement_mode_ticks;
	byte field_28[0x24];
	short jump_cooldown_ticks;
	byte field_4e[2];
	long prop_ref_index;
	short body_marker_side;
	bool is_gathering;
	bool has_pending_velocity;
	point3f pending_velocity;
	byte field_64[4];
	real current_wander_x;
	byte field_6c[8];
	real previous_wander_x;
	byte field_78[8];
	vector3f forward;
	vector3f up;
	vector3f movement_input;
};

// The object fields that the steering reads.
struct s_swarm_steering_object
{
	byte field_0[0x14];
	long parent_index;
	byte field_18[0x58];
	vector3f forward;
	vector3f up;
	byte field_88[0xa4];
	word : 5;
	word is_airborne : 1;
	word : 10;
	byte field_12e[0x134 - 0x12e];
	dword controller_type;
	byte field_138[0x13a - 0x138];
	short ai_offset;
	byte field_13c[0x17c - 0x13c];
	byte physics_mode;
	byte field_17d[0x73];
	vector3f ground_normal;
};

// The distances in a character's swarm settings.
struct s_swarm_steering_distances
{
	real field_0;
	real scatter_distance;
	real field_8;
	real minimum_hold_distance;
	real maximum_hold_distance;
};

struct s_object_ai_data;
struct s_swarm_attachment_marker;
void *actor_get_character_swarm_settings(long actor_index);
void swarm_creature_update_countdown(long object_index, s_object_ai_data *creature);
bool swarm_target_get_location(long target_index, short target_type, long *object_index, point3f *position, vector3f *velocity);
real vector3f_normalize_get_length(vector3f *vector);
bool swarm_creature_solve_launch_velocity(long object_index, point3f const *target_position, real speed, real maximum_speed, vector3f *launch_velocity);
long game_time_seconds_to_ticks(real seconds);
byte creature_is_playing_request(long object_index);
void object_detach_from_parent(long object_index);
point3f *object_get_world_position(long object_index, point3f *result);
bool swarm_creature_attach_to_body(long object_index, s_swarm_attachment_marker const *marker, vector3f const *direction, long body_object_index);
bool swarm_creature_get_script_movement(long object_index, vector3f *forward, vector3f *movement_input);
void swarm_creature_align_facing(long object_index, s_swarm_creature_motion *creature);

// The unit vector straight back, for creatures that back off.
vector3f *g_real_math_backward3d = (vector3f *)&g_matrix4x3_negative_identity.forward;

// The vector from one point to another.
__forceinline void swarm_get_displacement(point3f const *to, point3f const *from, vector3f *displacement)
{
	displacement->i = to->x - from->x;
	displacement->j = to->y - from->y;
	displacement->k = to->z - from->z;
}

// Turns the order of the swarm's actor into the facing, the movement and the leaps of one creature. A
// creature that has a parent gets order 4 instead, and one that is sent to a body order 5.
// @retail 0x28e770
void __stdcall swarm_creature_update_steering(long actor_index, long object_index)
{
	s_swarm_actor_orders *actor = &((s_swarm_actor_orders *)g_actors->data)[actor_index & 0xffff];
	s_swarm_steering_object *object = (s_swarm_steering_object *)handler_object_get(object_index);
	s_swarm_steering_distances *settings = (s_swarm_steering_distances *)actor_get_character_swarm_settings(actor_index);
	if (!object->controller_type)
	{
		s_swarm_creature_motion *creature = (s_swarm_creature_motion *)((byte *)object + object->ai_offset);
		if (creature && settings)
		{
			s_swarm_gather_state *swarm = (s_swarm_gather_state *)perception_get(actor->group_index);
			swarm_creature_update_countdown(object_index, (s_object_ai_data *)creature);
			short order = actor->steering_order;
			short order_target_type = actor->target_type;
			long order_target_index = actor->target_index;
			if (creature->attachment_flags & 1)
			{
				order = 4;
				order_target_type = 1;
				order_target_index = object->parent_index;
			}
			else if (creature->prop_ref_index != NONE)
			{
				order = 5;
				order_target_type = 2;
				order_target_index = creature->prop_ref_index;
			}
			point3f target_position;
			vector3f direction;
			long target_object_index;
			vector3f target_velocity;
			bool has_target = swarm_target_get_location(order_target_index, order_target_type, &target_object_index, &target_position, &target_velocity);
			vector3f *object_forward = &object->forward;
			creature->forward = *object_forward;
			creature->up = object->up;
			creature->movement_input = *g_real_math_zero_vector3d;
			if (order != creature->steering_order)
				creature->movement_mode_ticks = 0;
			else
				creature->movement_mode_ticks++;
			vector3f target_direction;
			s_object_marker marker;
			switch (order)
			{
			case 0:
			{
				// Save the swarm center if no gathering point is set. Return from more than 3 units
				// away until less than 1 unit away. Wandering can still change the movement afterward.
				if (!swarm->has_gather_position)
				{
					swarm->gather_position = swarm->position;
					swarm->has_gather_position = true;
				}
				real gather_offset_x = swarm->gather_position.x - creature->position.x;
				real gather_offset_y = swarm->gather_position.y - creature->position.y;
				real gather_offset_z = swarm->gather_position.z - creature->position.z;
				real gather_distance_squared = gather_offset_z * gather_offset_z + gather_offset_y * gather_offset_y + gather_offset_x * gather_offset_x;
				if (creature->is_gathering || gather_distance_squared > 9.0f)
				{
					if (gather_distance_squared < 1.0f)
						creature->is_gathering = false;
					else
					{
						vector3f goal_direction;
						swarm_get_displacement(&swarm->gather_position, &creature->position, &goal_direction);
						if (vector3f_normalize_get_length(&goal_direction) > 0.0f)
						{
							creature->forward = goal_direction;
							creature->movement_input = *g_real_math_forward3d;
						}
						creature->is_gathering = true;
					}
				}
				break;
			}
			case 1:
			case 2:
				// Run at the target and try a leap when facing within about 18 degrees of it.
				// Hold distance during the 1 to 3 second cooldown, which counts down only on the
				// ground with no leap pending.
				if (has_target)
				{
					swarm_get_displacement(&target_position, &creature->position, &target_direction);
					real target_distance = vector3f_normalize_get_length(&target_direction);
					if (target_distance > 0.0f && !creature->has_pending_velocity && !(bool)object->is_airborne)
					{
						if (creature->jump_cooldown_ticks > 0)
							goto hold_distance;
						creature->forward = target_direction;
						creature->movement_input = *g_real_math_forward3d;
						if (dot3f(&creature->forward, object_forward) > 0.95f)
						{
							// The original gives the target's velocity here, where its position belongs.
							if (swarm_creature_solve_launch_velocity(object_index, (point3f const *)&target_velocity, 0.9f, 2.7f, (vector3f *)&creature->pending_velocity))
							{
								real jump_delay = random_real_between((dword *)g_random_seeds, NULL, 0, 1.0f, 3.0f);
								creature->has_pending_velocity = true;
								creature->jump_cooldown_ticks = (short)game_time_seconds_to_ticks(jump_delay);
							}
						}
					}
				}
				break;
			case 3:
			hold_distance:
				// Goes to the target when too far, backs off when too near and else only faces it. Wandering
				// that would work against this is taken away.
				if (has_target)
				{
					swarm_get_displacement(&target_position, &creature->position, &target_direction);
					real distance_to_target = vector3f_normalize_get_length(&target_direction);
					if (distance_to_target > 0.0f)
					{
						creature->forward = target_direction;
						if (distance_to_target > settings->maximum_hold_distance)
						{
							creature->movement_input = *g_real_math_forward3d;
							if (creature->current_wander_x < 0.0f) creature->current_wander_x = 0.0f;
							if (creature->previous_wander_x < 0.0f) creature->previous_wander_x = 0.0f;
						}
						else if (distance_to_target < settings->minimum_hold_distance)
						{
							creature->movement_input = *g_real_math_backward3d;
							if (creature->current_wander_x > 0.0f) creature->current_wander_x = 0.0f;
							if (creature->previous_wander_x > 0.0f) creature->previous_wander_x = 0.0f;
						}
					}
				}
				break;
			case 4:
				// Rides its parent. After more than a second, and when no requested animation plays any more,
				// it lets go and leaps away from the parent, to a point one unit to the side.
				if (!creature_is_playing_request(object_index) && (real)creature->movement_mode_ticks * g_game_time_globals->rate > 1.0f)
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
							vector3f_add((vector3f const *)&placed_point, &offset, (vector3f *)&target_position);
							if (swarm_creature_solve_launch_velocity(object_index, &target_position, 0.9f, 2.7f, (vector3f *)&creature->pending_velocity))
								creature->has_pending_velocity = true;
						}
					}
				}
				break;
			case 5:
				// Approach the chosen body marker and attach at a nonzero distance under 0.2 units.
				// Drop the target if the marker is missing or nearly opposite the ground normal.
				// On slopes under 45 degrees, nearly parallel also counts. Both tests require ground contact.
				if (has_target)
				{
					short marker_count = 0;
					switch (creature->body_marker_side)
					{
					case 0: marker_count = object_find_markers(target_object_index, 0xf0005b4, &marker, 1, false); break;
					case 1: marker_count = object_find_markers(target_object_index, 0xe0005b5, &marker, 1, false); break;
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
						creature->movement_input = *g_real_math_forward3d;
						if (marker_distance < 0.2f)
						{
							swarm_creature_attach_to_body(object_index, (s_swarm_attachment_marker const *)&marker, &direction, target_object_index);
							break;
						}
						if (object->physics_mode != 1 || (bool)object->is_airborne)
							break;
						vector3f const *facing = &object->ground_normal;
						real normal_alignment = dot3f(facing, &direction);
						if (!(normal_alignment < -0.99f || (facing->k > 0.70710677f && normal_alignment > 0.99f)))
							break;
					}
					creature->prop_ref_index = NONE;
				}
				break;
			case 6:
				// Scatters: runs from the target up to scatter_distance, then stops and turns to it. On the
				// way it is pushed away from the middle of the swarm. The push fades in 3 seconds and then
				// becomes a pull, which grows until second 5.
				if (has_target)
				{
					swarm_get_displacement(&creature->position, &target_position, &target_direction);
					real distance_from_target = vector3f_normalize_get_length(&target_direction);
					if (distance_from_target > 0.0f)
					{
						if (distance_from_target < settings->scatter_distance)
						{
							creature->forward = target_direction;
							creature->movement_input = *g_real_math_forward3d;
							swarm_get_displacement(&creature->position, &swarm->position, &direction);
							if (vector3f_normalize_get_length(&direction) > 0.0f)
							{
								real scatter_seconds = (real)creature->movement_mode_ticks * g_game_time_globals->rate;
								scatter_seconds = scatter_seconds < 0.0f ? 0.0f : scatter_seconds > 5.0f ? 5.0f : scatter_seconds;
								vector3f contribution;
								vector3f_scale(&direction, (1.0f - scatter_seconds * (1.0f / 3.0f)) * 2.0f, &contribution);
								vector3f_add(&creature->forward, &contribution, &creature->forward);
								if (vector3f_normalize_get_length(&creature->forward) == 0.0f)
									creature->forward = target_direction;
							}
						}
						else
						{
							vector3f_scale(&target_direction, -1.0f, &creature->forward);
							creature->movement_input = *g_real_math_zero_vector3d;
						}
					}
				}
				break;
			case 7:
				swarm_creature_get_script_movement(object_index, &creature->forward, &creature->movement_input);
				break;
			}
			creature->steering_order = order;
			if (order != 0) swarm->has_gather_position = false;
			swarm_creature_align_facing(object_index, creature);
		}
	}
}
