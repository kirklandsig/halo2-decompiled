// @flags /O2 /arch:SSE /Gr
/* How an actor judges its situation: how well it hears and sees, how threatening each prop is and which one
   it targets, how alert it is, and whether it stands in a friend's line of fire. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "props.h"
#include <math.h>
#include "ai_clumps.h"
#include "object_markers.h"
#include "ai_dialogue_requests.h"
#include "object_queries.h"
#include "sound_cluster_audibility.h"
#include "units.h"
#include "actor_character_variants.h"
#include "data_array.h"
#include "prop_tracking_samples.h"
#include "vector_products.h"
#include "game_engine_events.h"
#include "player_queries.h"
#include <string.h>

__forceinline void object_get_forward(long object_index, vector3f *forward);
point3f *object_get_world_position(long object_index, point3f *result);
long game_time_seconds_to_ticks(real seconds);
long character_get_player_stare_delays(long index);
long actor_resolve_object_prop(long object_index, long actor_index, bool create);
void creature_get_head_position(long object_index, point3f *point);
real vocalization_get_player_weight(long object_index);

/* Other actors look at point, which can differ from the object center. */
struct s_object_motion_view
{
	point3f point;
	point3f center;
	byte unknown18[0xc];
	long location[2];
	vector3f velocity;
};

// Gets the sight point (the head of a unit or creature) and the center of an object, and the location and
// velocity of its outermost parent.
// @retail 0x2640c0
void prop_sample_object_motion(long object_index, s_object_motion_view *result)
{
	long const *object_reference = &object_index;
	s_slot_object_view *object = object_get(object_index);
	long root_index = NONE;
	for (long index = object_index; index != NONE; index = object_get(index)->parent_index)
		root_index = index;
	s_slot_object_view *root = object_get(root_index);
	object_get_world_position(object_index, &result->center);
	result->velocity = root->velocity;
	result->location[0] = *(long *)((byte *)root + 0x28);
	result->location[1] = *(long *)((byte *)root + 0x2c);
	if ((1 << object->type) & 3)
	{
		s_object_marker marker;
		object_find_markers(*object_reference, 0x4000095, &marker, 1, false);
		result->point = *(point3f *)((byte *)&marker + 0x60);
	}
	else if (object->type == 12)
		creature_get_head_position(*object_reference, &result->point);
	else
		result->point = result->center;
}

// Requests line 0xb7 once per hostile prop when it is the target, has dealt at least 2 damage (at most
// 1 per hit) and rates below threat level 9. The actor needs two known enemies and a positive result from
// vocalization_get_player_weight for its unit.
// @retail 0x266540
void actor_call_out_attacker(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long index = *(long *)((byte *)actor + 0x338);
	if (index != NONE)
	{
		long object_index = actor->unit_index;
		if (object_index != NONE && *(char *)((byte *)actor + 0x324) >= 2)
		{
			s_prop_node *node = (s_prop_node *)prop_ref_get(index);
			s_ai_prop *prop = prop_get(node->prop_index);
			if (!prop->was_attacker_announced && prop->is_hostile && *(real *)((byte *)prop + 0x2c) >= 2.0f)
			{
				s_prop_tracking_view *view = prop_view_get_from_node(node);
				// Ticks since first sight must exceed eight times the seconds per tick in the original.
				if (view->first_seen_time != NONE && *(short *)view < 9 &&
					(real)(g_game_time_globals->game_time - view->first_seen_time) > g_game_time_globals->rate * 8.0f &&
					vocalization_get_player_weight(object_index) > 0.0f)
				{
					ai_dialogue_request_actor_line(0xb7, *actor_reference, NULL, node->object_index, NONE);
					prop->was_attacker_announced = 1;
				}
			}
		}
	}
}

bool prop_is_marked_unreachable(long prop_index);
bool actor_can_fire(long actor_index);
void *actor_get_character_melee_settings(long actor_index);
void *actor_get_current_weapon_settings(long actor_index);
long vehicle_find_player_rider(long object_index, long *rider_index);

// Scores noticed, hostile props of type 1 or 6 by distance, weapon range, awareness and strength advantage.
// Ignored props, type 15 objects and props dead for at least five seconds score zero. Priority, current
// focus and a friendly player rider's facing can add bonuses.
// @retail 0x265d30
real __stdcall actor_score_target(long actor_index, long prop_index)
{
	long const *actor_reference = &actor_index;
	long const *prop_reference = &prop_index;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *node = prop_ref_get(prop_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	s_actor_object_observation *state = prop_state_get_from_ref(node);
	s_prop_tracking_view *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking) view = &tracking->view;
	}
	if (*(bool *)((byte *)prop + 0x26) || !prop->is_hostile || node->state <= 0 ||
		(state->has_depleted_body && *(short *)((byte *)state + 0x5c) * g_game_time_globals->rate >= 5.0f) ||
		object_get(node->object_index)->type == 15 || (node->type != 1 && node->type != 6))
		return 0.0f;
	short state_score = 0;
	short range_score = 0;
	real current_bonus = 0.0f;
	short special_score = 0;
	real view_bonus = 0.0f;
	real direction_bonus = 0.0f;
	if (actor->is_swarm)
		range_score = 0;
	else if (prop_is_marked_unreachable(*prop_reference))
		range_score = 0;
	else if (*(bool *)((byte *)actor + 0x269))
		range_score = *(long *)((byte *)actor + 0x26c) == state->vehicle_index ? 10 : 0;
	else if (!actor_can_fire(*actor_reference))
	{
		real minimum = 0.0f;
		byte *settings = (byte *)actor_get_character_melee_settings(actor_index);
		if (settings) minimum = *(real *)(settings + 4);
		if (node->distance < 1.0f && !(node->state == 3 && view && view->is_last_position_checked))
			range_score = 10;
		else if (state->vehicle_index != NONE)
			range_score = 0;
		else if (state->is_submerged != *(bool *)((byte *)actor + 0x265))
			range_score = 10;
		else if (minimum > node->distance)
			range_score = 10;
	}
	else
	{
		byte *settings = (byte *)actor_get_current_weapon_settings(actor_index);
		if (node->distance < 1.0f && !(node->state == 3 && view && view->is_last_position_checked))
			range_score = 7;
		else if (settings)
		{
			real minimum = *(real *)(settings + 0x18);
			s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
			if (variant)
			{
				switch (character_variant_weapon_range_index(variant))
				{
				case 1: minimum = *(real *)(settings + 0x28); break;
				case 2: minimum = *(real *)(settings + 0x30); break;
				}
			}
			if (minimum > node->distance) range_score = 5;
			else if (*(real *)(settings + 0xc) > node->distance) range_score = 3;
		}
	}
	if (state->has_depleted_body) state_score = 1;
	else if (view && !actor->is_swarm && view->is_recent_attacker) state_score = 6;
	else if (node->state >= 1)
	{
		if (actor->is_swarm) state_score = 2;
		else if (view && (view->visibility == 0 || view->visibility == 1))
			state_score = state->has_fired_recently && view->facing_category <= 1 ? 5 : 4;
		else if (node->state >= 3)
			state_score = !view || view->is_last_position_checked ? 1 : 2;
		else state_score = 3;
	}
	if (*prop_reference == *(long *)((byte *)actor + 0x338) && actor->alert_state >= 5 && !state->has_depleted_body)
		current_bonus = *(bool *)((byte *)actor + 0x354) ? 0.2f : 2.0f;
	if (state->has_target_priority_bonus) special_score = 10;
	if (view)
	{
		view_bonus = (real)(view->strength_advantage * 0.3);
		if (view_bonus < 0.0f) view_bonus = 0.0f;
		else if (view_bonus > 3.0f) view_bonus = 3.0f;
	}
	real distance_bonus = 5.0f / (node->distance * 0.1f + 1.0f);
	if (*(long *)((byte *)actor + 0x26c) != NONE && actor->team != NONE && !team_is_enemy(actor->team, 1))
	{
		long rider_index;
		vehicle_find_player_rider(*(long *)((byte *)actor + 0x26c), &rider_index);
		if (rider_index != NONE)
		{
			s_slot_object_view *rider = object_get(rider_index);
			vector3f delta;
			if (view) delta = *(vector3f *)((byte *)view + 0x2c);
			else
			{
				vector3d_from_points3d((point3f const *)((byte *)actor + 0x238), &state->position, &delta);
			}
			direction_bonus = 0.0f > dot3f((vector3f const *)((byte *)rider + 0x150), &delta) * 6.0f ? 0.0f : dot3f((vector3f const *)((byte *)rider + 0x150), &delta) * 6.0f;
		}
	}
	return ((real)(range_score + state_score) + (real)special_score + direction_bonus) + distance_bonus + view_bonus + current_bonus;
}

void *actor_get_character_situation_entry(long actor_index);
bool location_is_hard_to_see_in(s_location const *location);

/* The listener uses this position, facing and cluster to judge a sound. */
struct s_perception_origin_view
{
	point3f point;
	byte unknown0c[0xc];
	vector3f direction;
	s_location location;
};

// Returns 0 for an inaudible sound, 3 for an audible type of 3 or higher and 2 for other audible sounds.
// Type 0 is silent. Types 1 through 4 use 45%, 100%, 70% and 20% of hearing range, respectively.
// Sounds behind the actor, activity modes 1 and 3, poor visibility and modes other than 0 or 1 cut range.
// @retail 0x263ed0
short actor_rate_audibility(long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode)
{
	short const *type_reference = &type;
	short const *mode_reference = &mode;
	s_actor_view *actor = actor_get(actor_index);
	byte *settings = (byte *)actor_get_character_situation_entry(actor_index);
	short result = 0;
	if (settings && type && origin->location.cluster_index != NONE && location->cluster_index != NONE)
	{
		vector3f delta;
		vector3d_from_points3d(&origin->point, point, &delta);
		real range = *(real *)(settings + 0x18);
		real distance_squared = length_sq3f(&delta);
		if (dot3f(&origin->direction, &delta) < 0.0f)
			range *= 0.8f;
		if (actor->activity_mode == 3)
			range *= 0.7f;
		else if (actor->activity_mode == 1)
			range *= 0.4f;
		if (*type_reference == 4)
			range *= 0.2f;
		else if (*type_reference == 1)
			range *= 0.45f;
		else if (*type_reference == 3)
			range *= 0.7f;
		if (location_is_hard_to_see_in(&origin->location) || location_is_hard_to_see_in(location))
			range *= 0.25f;
		if (*mode_reference != 0 && *mode_reference != 1)
			range *= 0.7f;
		if (range * range > distance_squared)
		{
			long cluster_a = origin->location.cluster_index;
			long cluster_b = location->cluster_index;
			s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
			if (!sound_cluster_pair_is_blocked(bsp, cluster_b, cluster_a))
			{
				// The path through clusters counts a third extra and never less than direct distance.
				real distance = sound_cluster_pair_distance(bsp, cluster_b, cluster_a) * 1.3333333730697632f;
				real direct_distance = (real)sqrt(distance_squared);
				distance = distance > direct_distance ? distance : direct_distance;
				if (range > distance)
					result = 2 + (*type_reference >= 3);
			}
		}
	}
	return result;
}

/* The sight part of the character's situation settings. distance_limit is the range of sight straight ahead
   and far_rate the one at the angle far_distance. near_distance, far_distance and maximum_distance are
   angles from straight ahead, in radians. */
struct s_distance_rates_view
{
	byte flags;
	byte unknown01[3];
	real distance_limit;
	real near_distance;
	real far_distance;
	real maximum_distance;
	real far_rate;
};

// Gives the two ranges of sight at an angle from straight ahead: primary, within which the actor sees
// something at all, and the shorter secondary, within which it sees well. Both are zero beyond the field of
// view. distance is the angle in radians, rate the range straight ahead and scale a factor for both.
// @retail 0x263d70
void actor_interpolate_sight_ranges(long actor_index, real distance, real rate, real scale, real *secondary, real *primary)
{
	s_distance_rates_view *settings = (s_distance_rates_view *)actor_get_character_situation_entry(actor_index);
	real a = 0.0f;
	real b = 0.0f;
	if (settings)
	{
		if (distance > settings->maximum_distance)
		{
			a = 0.0f;
			b = 0.0f;
		}
		else
		{
			real near_rate = rate * scale;
			real far_rate = settings->far_rate * scale;
			real near_secondary = near_rate * 0.7f;
			real far_secondary = far_rate * 0.7f;
			if (far_secondary > 3.5f)
				far_secondary = 3.5f;
			if (distance > settings->far_distance)
			{
				a = far_rate;
				b = far_secondary;
			}
			else
			{
				real near_distance = settings->near_distance;
				real secondary_distance = near_distance * 0.8f;
				if (distance < near_distance)
					a = near_rate;
				else
				{
					real range = settings->far_distance - near_distance;
					if (range <= 0.0f)
						a = far_rate;
					else
					{
						real fraction = (distance - near_distance) / range;
						a = (1.0f - fraction) * near_rate + fraction * far_rate;
					}
				}
				if (distance < secondary_distance)
					b = near_secondary;
				else
				{
					real range = settings->far_distance - secondary_distance;
					if (range <= 0.0f)
						b = far_secondary;
					else
					{
						real fraction = (distance - secondary_distance) / range;
						b = (1.0f - fraction) * near_secondary + fraction * far_secondary;
					}
				}
			}
		}
	}
	*primary = a;
	*secondary = b;
}

PRIVATE inline real basis_dot3f(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

// Gives the two ranges of sight for a direction, with the axes of the eyes: forward, left and up. Both are
// zero for more than 30 degrees up or 45 degrees down.
// @retail 0x263740
void actor_get_directional_sight_ranges(long actor_index, vector3f const *direction, vector3f const *axis_a,
	vector3f const *axis_b, vector3f const *axis_c, real rate, real scale, real *secondary, real *primary)
{
	vector3f components;
	components.i = basis_dot3f(axis_a, direction);
	components.j = basis_dot3f(axis_b, direction);
	components.k = basis_dot3f(axis_c, direction);
	real vertical = (real)atan2(components.k, sqrt(components.i * components.i + components.j * components.j));
	if (vertical > 0.5235987901687622f || vertical < -0.7853981852531433f)
	{
		*secondary = 0.0f;
		*primary = 0.0f;
	}
	else
		actor_interpolate_sight_ranges(actor_index, (real)fabs(atan2(components.j, components.i)), rate, scale, secondary, primary);
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);
bool line_plane_intersection_parameter(point3f const *point, vector3f const *direction, plane3f const *plane, real *distance);
real vector3f_normalize_get_length(vector3f *vector);

// Rates sight from 0 (unseen) to 1 (barely visible), 2 (clear) or 3 (clear and closer than 6 units).
// Mode 0 allows all ratings, mode 1 allows at most 1 and other modes give 0. Only a failed distance
// test against the base or posture-adjusted range sets out_of_range. The caller must clear it.
// @retail 0x263810
short actor_rate_visual_detection(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short mode, bool use_facing, bool *out_of_range)
{
	long result = 0;
	if (mode == 0 || mode == 1)
	{
		s_actor_view *actor = actor_get(actor_index);
		s_distance_rates_view *settings = (s_distance_rates_view *)actor_get_character_situation_entry(actor_index);
		if (settings)
		{
			real range = settings->distance_limit;
			vector3f delta;
			delta.i = point->x - origin->x;
			delta.j = point->y - origin->y;
			delta.k = point->z - origin->z;
			// For a non-swarm actor, move along the segment as far as eye level or the endpoint.
			if (endpoint && !actor->is_swarm)
			{
				vector3f motion;
				vector3d_from_points3d(point, endpoint, &motion);
				if (length_sq3f(&motion) > 0.002500000176951289f)
				{
					plane3f plane;
					plane.n = *(vector3f *)((byte *)actor + 0x2c0);
					plane.d = origin->y * plane.n.j + origin->z * plane.n.k + origin->x * plane.n.i;
					real amount;
					if (line_plane_intersection_parameter(point, &motion, &plane, &amount))
					{
						amount = PIN(amount, 0.0f, 1.0f);
						if (amount > 0.0f)
						{
							point3f clipped;
							clipped.x = motion.i * amount + point->x;
							clipped.y = motion.j * amount + point->y;
							clipped.z = motion.k * amount + point->z;
							vector3d_from_points3d(origin, &clipped, &delta);
						}
					}
				}
			}
			real distance_squared = length_sq3f(&delta);
			if (range * range > distance_squared)
			{
				real scale = 1.0f;
				// Postures 0 and 1 cut range to 30% and 70% unless settings bit 0 is set.
				if (!(settings->flags & 1))
				{
					switch (posture)
					{
					case 0: scale = 0.3f; break;
					case 1: scale = 0.7f; break;
					}
				}
				real scaled_range = scale * range;
				if (scaled_range * scaled_range > distance_squared)
				{
					real secondary, primary;
					// Swarms and actors that ignore facing see equally far in all directions.
					if (!actor->is_swarm && use_facing)
					{
						actor_get_directional_sight_ranges(actor_index, &delta, (vector3f *)((byte *)actor + 0x2a8),
							(vector3f *)((byte *)actor + 0x2b4), (vector3f *)((byte *)actor + 0x2c0),
							range, scale, &secondary, &primary);
						long object_index = *(long *)((byte *)actor + 0x26c);
						if (object_index != NONE)
						{
							// Each player in the vehicle can extend sight along their own line of view.
							s_object_seat seats[64];
							short count = unit_get_seat_list(object_index, seats, 64);
							for (short i = 0; i < count; ++i)
							{
								s_object_seat const *seat = &seats[i];
								long occupant = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
								if (occupant != NONE)
								{
									// The direct lookup matches the original's code.
									s_slot_object_view *object = (s_slot_object_view *)((s_object_header_view *)g_object_headers->data)[occupant & 0xffff].object;
									if (object->player_index != NONE)
									{
										vector3f side, up;
										cross3f(g_real_math_up3d, &object->look_direction, &side);
										vector3f_normalize_get_length(&side);
										cross3f(&object->look_direction, &side, &up);
										real a, b;
										actor_get_directional_sight_ranges(actor_index, &delta, &object->look_direction, &side, &up, range, scale, &a, &b);
										if (a > secondary) secondary = a;
										if (b > primary) primary = b;
									}
								}
							}
						}
					}
					else
					{
						primary = scaled_range;
						secondary = scaled_range * 0.7f;
					}
					if (mode == 0 && secondary * secondary > distance_squared)
					{
						if (distance_squared < 36.0f)
							result = 3;
						else
							result = 2;
					}
					else if (primary * primary > distance_squared)
						result = 1;
				}
				else
				{
					if (out_of_range) *out_of_range = true;
				}
			}
			else
			{
				if (out_of_range) *out_of_range = true;
			}
		}
	}
	return result;
}

/* Each threat level requests an alert state. */
short const g_actor_threat_alert_table[13] = { 1, 1, 2, 3, 4, 6, 7, 8, 8, 9, 9, 9, 9 };
/* The clump state sets a lower bound on alertness. */
short g_actor_clump_minimum_alertness_table[4] = { 0, 0, 2, 3 };
/* The variant can keep alertness from dropping below this level once reached. */
short g_actor_variant_minimum_alertness_table[3] = { 1, 2, 3 };

#define MAX(a, b) ((a) > (b) ? (a) : (b))

void *actor_get_character_variant(long actor_index);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);

// A command script can fix alertness. Otherwise the greatest threat, clump and hazards set the minimum.
// Below 3, a squad order can raise it. If the order does not, the variant can preserve a level already
// reached. A jump from below 2 to at least 3 requests behavior 7 and changes alertness immediately.
// @retail 0x2662f0
void actor_update_alert_state(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(*actor_reference);
	short desired;
	long task_index = actor->first_command_script_index;
	if (task_index != NONE)
	{
		byte *task = g_command_scripts->data + (task_index & 0xffff) * 0xd4;
		if (*(short *)(task + 0x84) > 0)
		{
			desired = *(short *)(task + 0x84) - 1;
			*(long *)actor->alert_decay_ticks = 0;
			goto update;
		}
	}
	desired = g_actor_threat_alert_table[actor->threat_level];
	{
		short clump_minimum = 1;
		short recent_minimum = 0;
		if (actor->clump_object_index != NONE)
		{
			s_clump *group = (s_clump *)(g_clumps->data + (actor->clump_object_index & 0xffff) * 0x50);
			clump_minimum = g_actor_clump_minimum_alertness_table[group->state];
		}
		if (actor->vehicle_index == NONE && desired == 1 && actor->alert_state == 0)
			desired = 0;
		if (actor->hazard_type > 0)
			recent_minimum = 2;
		desired = MAX(desired, MAX(clump_minimum, recent_minimum));
	}
	if (desired < 3)
	{
		if (actor->alert_state > 3)
		{
			actor->alert_state = 3;
			*(long *)actor->alert_decay_ticks = 0;
		}
		{
			byte *definition = NULL;
			if (actor->squad_index != NONE)
			{
				byte *squad = g_squads->data + (actor->squad_index & 0xffff) * 0x98;
				definition = *(short *)(squad + 0x2a) != NONE ?
					*(byte **)((byte *)g_scenario + 0x244) + *(short *)(squad + 0x2a) * 0x7c : NULL;
			}
			if (definition && desired < *(short *)(definition + 0x28) - 1)
				desired = *(short *)(definition + 0x28) - 1;
			else
			{
				byte *variant = (byte *)actor_get_character_variant(*actor_reference);
				if (variant)
				{
					short level = g_actor_variant_minimum_alertness_table[*(short *)(variant + 0x20)];
					if (actor->alert_state >= level && desired < level)
						desired = level;
				}
			}
		}
		if (desired < actor->alert_state)
		{
			short timer = *(short *)actor->alert_decay_ticks;
			desired = actor->alert_state;
			switch (actor->alert_state)
			{
			// The original allows an immediate drop to 2 and tests the same timer for 15 seconds.
			case 3:
				if (timer * g_game_time_globals->rate >= 0.0f)
					desired = 2;
				else
					break;
			case 2:
				if (timer * g_game_time_globals->rate >= 15.0f)
					desired = 1;
				break;
			}
		}
		else
			*(long *)actor->alert_decay_ticks = 0;
	}
	else
		*(long *)actor->alert_decay_ticks = 0;
update:
	if (actor->alert_state != desired)
	{
		if (desired >= 3 && actor->alert_state < 2)
			actor_behavior_queue_request(*actor_reference, 7, 2, 3, 1, 42, 3);
		*(long *)actor->alert_decay_ticks = 0;
		actor->alert_state = desired;
	}
	else
		++*(long *)actor->alert_decay_ticks;
	if (actor->alert_state >= 7)
		*(bool *)((byte *)actor + 0x8c) = true;
}

// Gives one of three tiers for how fast the actor notices props: 2 from alert state 3 on, else 1 from
// activity mode 4 on, else 0.
// @retail 0x263d30
long actor_get_detection_tier(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;
	if (actor->alert_state >= 3)
		result = 2;
	else
		result = actor->activity_mode >= 4;
	return result;
}

PRIVATE __forceinline s_prop_tracking_view *actor_tracked_prop_view(long prop_index)
{
	s_prop_node_view *node = prop_node_get(prop_index);
	s_prop_tracking_view *result = NULL;
	if (node->view_index != NONE)
	{
		byte *base = g_prop_trackings->data + (node->view_index & 0xffff) * sizeof(s_prop_tracking);
		if (base)
			result = (s_prop_tracking_view *)(base + 0x70);
	}
	return result;
}

// Notes that the actor failed to reach the prop, or clears that note, and recalculates the target score.
// @retail 0x265c30
void prop_mark_unreachable(long prop_index, long actor_index, bool active)
{
	s_prop_tracking_view *view = actor_tracked_prop_view(prop_index);
	if (view)
	{
		if (active)
			view->unreachable_time = g_game_time_globals->game_time;
		else
			view->unreachable_time = NONE;
		*(real *)((byte *)view + 0x3c) = actor_score_target(actor_index, prop_index);
	}
}

// Changes or clears the current target and recalculates the scores of both the old and new targets.
// @retail 0x267770
void actor_change_combat_focus(long prop_index, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long previous = *(long *)((byte *)actor + 0x338);
	*(long *)((byte *)actor + 0x338) = prop_index;
	if (previous != NONE)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(previous);
		if (view) *(real *)((byte *)view + 0x3c) = actor_score_target(*actor_reference, previous);
	}
	if (prop_index != NONE)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(prop_index);
		if (view) *(real *)((byte *)view + 0x3c) = actor_score_target(*actor_reference, *(long *)((byte *)actor + 0x338));
	}
}

// For types 1 and 6, levels 0 to 5 mean unnoticed, dead, search complete, last position checked,
// remembered or seen less than a second ago with a previous level of at least 5. Level 6 means perceived
// or just lost. A recent attack on the actor takes precedence over sight and gives level 12.
// @retail 0x267180
short prop_update_threat_level(s_prop_datum *node)
{
	s_prop_tracking_view *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	long result;
	short state = node->state;
	if (!state)
		result = 0;
	else if (node->type != 1 && node->type != 6)
		result = 0;
	else if (prop_state_get_from_ref(node)->has_depleted_body)
		result = 1;
	else if (view->is_recent_attacker)
		result = 12;
	else if (state >= 1 && state <= 2)
	{
		// A visible prop closer than one unit rates 11. Otherwise it rates 7 within 12 units,
		// overridden by 8 if facing the actor, 9 if also firing recently and 10 if also aiming closely.
		result = 6;
		if (node->visual_detection_level >= 1)
		{
			if (node->distance < 1.0f)
				result = 11;
			else
			{
				if (node->distance < 12.0f)
					result = 7;
				char level = view->facing_category;
				if (level <= 2)
				{
					result = 8;
					if (prop_state_get_from_ref(node)->has_fired_recently)
					{
						result = 9;
						if (level <= 1)
							result = 10;
					}
				}
			}
		}
	}
	else if (state >= 3)
	{
		if (view->is_search_complete)
			result = 2;
		else if (view->is_last_position_checked)
			result = 3;
		else if ((g_game_time_globals->game_time - view->last_seen_time) * g_game_time_globals->rate < 1.0f && *(short *)view >= 5)
			result = 5;
		else
			result = 4;
	}
	if (view)
		*(short *)view = (short)result;
	return (short)result;
}

struct s_actor_prop_iterator
{
	long index;
	long next;
};

PRIVATE __forceinline s_prop_node_view *actor_next_prop(s_actor_prop_iterator *iterator)
{
	s_prop_node_view *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = prop_node_get(index);
		iterator->index = index;
		iterator->next = node->next_index;
	}
	return node;
}

// Recalculates the target score for every prop the actor tracks.
// @retail 0x265cb0
void actor_refresh_target_scores(long actor_index)
{
	s_actor_prop_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_prop_view_fields *view = prop_node_view(node);
		if (view)
			view->target_score = actor_score_target(actor_index, iterator.index);
	}
}

// Clears the recent attacker flag and its timer for every prop the actor tracks.
// @retail 0x265bb0
void actor_clear_recent_attacker_flags(long actor_index)
{
	s_actor_prop_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(iterator.index);
		if (view)
		{
			view->is_recent_attacker = false;
			*(short *)((byte *)view + 0x28) = NONE;
		}
	}
}

/* Global AI settings define the thresholds for strong characters and powerful weapons. */
struct s_prop_thresholds
{
	byte unknown000[0x158];
	real actor_threshold;
	real object_threshold;
};

struct s_prop_threshold_table
{
	byte unknown000[0xc8];
	long count;
	s_prop_thresholds *entries;
};

long character_general_settings_get(long index);

long actor_find_active_weapon(long actor_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);

struct s_object_activity_flags
{
	byte unknown00[0x10a];
	word flag0 : 1;
	word flag1 : 1;
	word blocked : 1;
	word unused : 13;
};

/* The strength of a unit in combat, zero for a dead one: the base value of its character, or of a player
   from the globals, plus the values of its vehicle seat and its two weapons, plus a bonus from the globals
   while its actor pursues aggressively. */
// @retail 0x267370
real unit_get_combat_strength(long object_index)
{
	real result = 0.0f;
	if (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);
		byte *settings = NULL;
		if (((s_prop_threshold_table *)g_globals_tag)->count > 0)
			settings = (byte *)((s_prop_threshold_table *)g_globals_tag)->entries;
		if (!((bool)((s_object_activity_flags *)object)->blocked) && ((1 << object->type) & 3))
		{
			s_actor_view *actor = NULL;
			long actor_index = object->actor_index;
			if (actor_index != NONE)
				actor = actor_get(actor_index);
			long first;
			if (actor)
			{
				result = *(real *)((byte *)character_general_settings_get(actor->character_index) + 8);
				first = actor_find_active_weapon(actor_index);
			}
			else
			{
				first = unit_inventory_weapon_index(object_index, *(char *)((byte *)object + 0x212));
				if (object->player_index != NONE && settings)
					result = *(real *)(settings + 0x160);
			}
			long second = unit_inventory_weapon_index(object_index, *(char *)((byte *)object + 0x213));
			if (object->parent_index != NONE)
			{
				s_slot_object_view *parent = object_get(object->parent_index);
				if (parent->type == 1 && object->seat_index != NONE)
				{
					byte *tag = g_tag_instances[parent->tag_index & 0xffff].bytes;
					byte *seats = *(byte **)(tag + 0x1cc);
					result = *(real *)(seats + object->seat_index * 0xb0 + 0x38) + result;
				}
			}
			if (first != NONE)
				result = *(real *)(g_tag_instances[object_get(first)->tag_index & 0xffff].bytes + 0x238) + result;
			if (second != NONE)
				result = *(real *)(g_tag_instances[object_get(second)->tag_index & 0xffff].bytes + 0x238) + result;
			if (actor && actor->is_pursuing_aggressively && settings)
				result = *(real *)(settings + 0x164) + result;
		}
	}
	return result;
}

// Stores how much stronger the enemy is than the actor, with a minimum of zero.
// @retail 0x267700
void prop_update_strength_advantage(long actor_index, s_prop_datum *node, s_ai_prop *prop, s_prop_tracking_view *view)
{
	s_prop_datum *const *node_reference = &node;
	s_actor_view *actor = actor_get(actor_index);
	real value;
	if (prop->actor_index != NONE)
		value = *(real *)((byte *)actor_get(prop->actor_index) + 0x2cc);
	else
		value = unit_get_combat_strength((*node_reference)->object_index);
	value -= *(real *)((byte *)actor + 0x2cc);
	if (value < 0.0f)
		view->strength_advantage = 0.0f;
	else
		view->strength_advantage = value;
}

// Within 30 horizontal degrees of the firing direction, rates the offset from the line. A horizontal
// gap below 0.6 units and height between -0.5 and 0.9 give 2. A gap below 1.1 and height between -0.8
// and 1.2 give at least 1. All bounds are strict. Other positions score 0.
// @retail 0x267a80
short ai_rate_firing_line_proximity(point3f const *point, vector3f const *direction, point3f const *position, real *distance, vector3f *unknown)
{
	long result = 0;
	vector3f *offset = (vector3f *)unknown;
	if (distance)
		*distance = 0.0f;
	if (offset)
		*offset = *g_real_math_zero_vector3d;
	// Optional outputs give horizontal distance from point and, inside the cone, offset toward the line.
	point2f planar = *(point2f const *)direction;
	real magnitude = (real)sqrt(planar.x * planar.x + planar.y * planar.y);
	if (fabs(magnitude) < 0.0001f)
		magnitude = 0.0f;
	else
	{
		real scale = 1.0f / magnitude;
		planar.x *= scale;
		// The volatile read matches the original's code.
		planar.y = ((point2f volatile *)&planar)->y * scale;
	}
	if (magnitude > 0.0f)
	{
		vector3f delta;
		delta.i = position->x - point->x;
		delta.j = position->y - point->y;
		delta.k = position->z - point->z;
		real length = (real)sqrt(delta.i * delta.i + delta.j * delta.j);
		if (distance)
			*distance = length;
		real projection = delta.i * planar.x + delta.j * planar.y;
		if (projection > length * 0.8660253882408142f)
		{
			real scale = 0.0f - projection;
			delta.i = direction->i * scale + delta.i;
			delta.j = direction->j * scale + delta.j;
			delta.k = direction->k * scale + delta.k;
			if (offset)
			{
				offset->i = 0.0f - delta.i;
				offset->j = 0.0f - delta.j;
				offset->k = 0.0f - delta.k;
			}
			if (delta.k > -0.5f && delta.k < 0.9f)
				result = 2;
			else if (delta.k > -0.8f && delta.k < 1.2f)
				result = 1;
			else
				goto done;
			real squared = delta.i * delta.i + delta.j * delta.j;
			if (squared < 0.36000001430511475f)
				goto done;
			if (squared < 1.2100000381469727f)
			{
				result = 1;
				goto done;
			}
		}
	}
	result = 0;
done:
	return (short)result;
}

short ai_player_index_get(long player_index);
s_ai_player *ai_player_get(long player_index);
void unit_get_aim_direction(long unit_index, vector3f *vector);
bool actor_get_firing_direction(long actor_index, vector3f *direction);
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
real vector3f_normalize_get_length(vector3f *vector);

struct s_node_view;
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

// Gives the direction in which the unit behind a prop fires, and whether it does or may do so soon. A
// player does after a shot in the last 2.5 seconds or while aiming within 60 degrees of an enemy that the
// actor perceives or remembers. Swarms never do.
// @retail 0x267840
bool prop_get_firing_direction(long actor_index, long prop_index, vector3f *direction)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *node = prop_ref_get(prop_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	s_actor_object_observation *state = prop_state_get_from_ref(node);
	bool result = false;
	if (!prop->is_swarm)
	{
		if (prop->is_player_controlled)
		{
			s_slot_object_view *object = object_get(*(long *)((byte *)prop + 8));
			s_ai_player *player;
			if (object->player_index != NONE && (player = ai_player_get(object->player_index)) != NULL)
			{
				if (state->has_fired_recently)
					result = true;
				else
				{
					long now = g_game_time_globals->game_time;
					long rounded = real_to_long((real)g_game_time_globals->ticks_per_second * 2.5f);
					long elapsed = now - player->last_shot_time;
					result = false;
					if (elapsed < rounded) result = true;
				}
				unit_get_aim_direction(node->object_index, direction);
				if (!result && *(char *)((byte *)actor + 0x324) > 0)
				{
					s_iterator iterator;
					actor_prop_iterator_begin(actor_index, &iterator);
					s_prop_datum *other;
					while ((other = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
					{
						if (other->state >= 1 && prop_get(other->prop_index)->is_hostile)
						{
							s_actor_object_observation *other_state = prop_state_get_from_ref(other);
							vector3f delta;
							vector3d_from_points3d(&state->position, &other_state->position, &delta);
							if (vector3f_normalize_get_length(&delta) > 0.0f &&
								direction->i * delta.i + direction->j * delta.j + direction->k * delta.k > 0.5f)
							{
								result = true;
								break;
							}
						}
					}
				}
			}
		}
		else if (prop->actor_index != NONE)
			result = actor_get_firing_direction(prop->actor_index, direction);
	}
	else
		result = false;
	return result;
}

// Checks whether the base strength of the character meets the global actor threshold.
// @retail 0x267550
bool actor_has_high_base_strength(long actor_index)
{
	byte *definition = (byte *)character_general_settings_get(actor_get(actor_index)->character_index);
	bool result = false;
	if (definition && ((s_prop_threshold_table *)g_globals_tag)->count > 0)
		result = *(real *)(definition + 8) >= ((s_prop_threshold_table *)g_globals_tag)->entries->actor_threshold;
	return result;
}

/* The selected slot identifies the weapon the unit holds. */
struct s_equipped_object_view
{
	long tag_index;
	byte unknown004[0x212 - 4];
	char selected;
	byte unknown213[5];
	long objects[4];
};

// Checks whether the selected weapon of a unit meets the global weapon strength threshold. The volatile
// lookup is written this way to match the original's code.
// @retail 0x2675f0
bool unit_weapon_is_high_threat(long object_index)
{
	s_equipped_object_view *object = (s_equipped_object_view *)object_get(object_index);
	long held_index = NONE;
	short selected = object->selected;
	if (selected != NONE)
		held_index = object->objects[selected];
	bool result = false;
	if (held_index != NONE && ((s_prop_threshold_table *)g_globals_tag)->count > 0)
	{
		s_prop_thresholds *thresholds = ((s_prop_threshold_table *)g_globals_tag)->entries;
		real held_value = *(real *)(g_tag_instances[((s_equipped_object_view *)((s_object_header_view *)((s_record_pool volatile *)g_object_headers)->data)[held_index & 0xffff].object)->tag_index & 0xffff].bytes + 0x238);
		result = thresholds->object_threshold <= held_value;
	}
	return result;
}

#pragma inline_depth(0)
// Returns the threat level of the current target or zero if there is no tracked target. The pragma matches
// the original's code.
// @retail 0x2684f0
short actor_get_target_threat_level(s_actor_view *actor)
{
	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->prop_index);
		if (view)
			return view->threat_level;
	}
	return 0;
}
#pragma inline_depth(255)

long character_vitality_settings_get(long index);
short actor_behavior_find_level(long owner_index, short type);
struct s_node_view;
s_node_view *actor_advance_contact_walk(s_iterator *iterator);
void actor_reset_movement_goal(long actor_index);
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown);

long game_time_clock_tick_count(void);

// Uses the highest threat among known props to set felt threat (+0x3d4), factoring in damage at level 12.
// smoothed_threat follows with half-lives of about 0.25 seconds rising and 1 second falling.
// Checks friendly fire and sets activity mode from alertness.
// @retail 0x267c50
void actor_assess_friendly_fire_risk(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	byte *data = (byte *)actor;
	*(real *)(data + 0x3d4) = 0.0f;
	short level = *(short *)(data + 0x328);
	s_prop_threshold_table *table = (s_prop_threshold_table *)g_globals_tag;
	if (table && table->count > 0)
	{
		byte *values = (byte *)table->entries;
		if (level >= 12)
		{
			real threshold_a = 0.25f, threshold_b = 0.25f;
			byte *settings = (byte *)character_vitality_settings_get(actor->character_index);
			if (settings)
			{
				if (*(real *)(settings + 0x60) > 0.0f) threshold_a = *(real *)(settings + 0x60);
				if (*(real *)(settings + 0x5c) > 0.0f) threshold_b = *(real *)(settings + 0x5c);
			}
			if (*(real *)(data + 0x2d8) > threshold_a) *(real *)(data + 0x3d4) = *(real *)(values + 0x2c);
			else if (*(real *)(data + 0x2d8) > 0.0f) *(real *)(data + 0x3d4) = *(real *)(values + 0x28);
			else if (*(real *)(data + 0x2dc) > threshold_b) *(real *)(data + 0x3d4) = *(real *)(values + 0x24);
			else *(real *)(data + 0x3d4) = *(real *)(values + 0x20);
		}
		else if (level >= 11) *(real *)(data + 0x3d4) = *(real *)(values + 0x18);
		else if (level >= 10) *(real *)(data + 0x3d4) = *(real *)(values + 0x10);
		else if (level >= 9) *(real *)(data + 0x3d4) = *(real *)(values + 8);
		else if (level >= 8) *(real *)(data + 0x3d4) = *(real *)values;
		else *(real *)(data + 0x3d4) = 0.0f;
	}
	real decay;
	if (*(real *)(data + 0x3d4) > *(real *)(data + 0x3d8))
		decay = expf(-0.6931471824645996f / real_to_long((real)g_game_time_globals->ticks_per_second * 0.25f));
	else
		decay = expf(-0.6931471824645996f / real_to_long((real)g_game_time_globals->ticks_per_second));
	real difference = *(real *)(data + 0x3d4) - *(real *)(data + 0x3d8);
	real blend = 1.0f - decay;
	*(real *)(data + 0x3d8) += difference * blend;
	// Actors friendly to team 1 scan on foot unless pursuing aggressively, running a command script,
	// retreating or making a melee attack.
	if (actor->team != NONE && !team_is_enemy(actor->team, 1) &&
		*(long *)(data + 0x26c) == NONE && !*(bool *)(data + 0x225) && actor->first_command_script_index == NONE &&
		actor_behavior_find_level(actor_index, 0x38) == NONE && actor_behavior_find_level(actor_index, 0x10) == NONE &&
		actor_behavior_find_level(actor_index, 0x11) == NONE)
	{
		bool moving_toward = false, nearby_player = false;
		bool check_target = actor_get_target_threat_level(actor) > 6;
		vector3f target_direction;
		if (check_target)
		{
			s_prop_tracking_view *view = prop_view_get_by_index(*(long *)(data + 0x338));
			if (view) target_direction = *(vector3f *)((byte *)view + 0x2c);
		}
		// Flags record a player's line of fire (+0x3dc), movement into it (+0x3dd), any friendly
		// line (+0x3de) and a friend in the way of a target above threat level 6 (+0x3df).
		if (actor->alert_state > 5)
		{
			s_iterator iterator;
			actor_prop_iterator_begin(actor_index, &iterator);
			s_prop_datum *node;
			while ((node = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
			{
				s_actor_object_observation *state = prop_state_get_from_ref(node);
				if (!prop_get(node->prop_index)->is_hostile && !prop_state_get_from_ref(node)->has_depleted_body &&
					!prop_get(node->prop_index)->is_swarm &&
					(prop_get(node->prop_index)->is_player_controlled || state->vehicle_index == NONE))
				{
					vector3f direction;
					if (prop_get_firing_direction(actor_index, iterator.index, &direction))
					{
						bool active = false;
						vector3f offset = {0.0f, 0.0f, 0.0f};
						short proximity = ai_rate_firing_line_proximity(&state->position, &direction,
							(point3f *)(data + 0x238), NULL, &offset);
						if (proximity >= 1)
						{
							*(bool *)(data + 0x3de) = true;
							if (prop_get(node->prop_index)->is_player_controlled)
							{
								*(bool *)(data + 0x3dc) = true;
								nearby_player = true;
							}
						}
						if (state->has_fired_recently) active = true;
						else
						{
							long player_index = object_get(node->object_index)->player_index;
							s_ai_player *player;
							if (player_index != NONE && (player = ai_player_get(player_index)) != NULL)
								active = game_time_clock_tick_count() - player->last_shot_time < real_to_long((real)g_game_time_globals->ticks_per_second * 2.5f);
						}
						if (prop_get(node->prop_index)->is_player_controlled && active)
						{
							real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
							if (distance_squared < 1.0f && *(bool *)(data + 0x5d0))
							{
								vector3f movement = *(vector3f *)(data + 0x5ec);
								if (vector3f_normalize_get_length(&movement) > 0.0f)
								{
									point3f ahead;
									ahead.x = movement.i * 0.4f + *(real *)(data + 0x238);
									ahead.y = movement.j * 0.4f + *(real *)(data + 0x23c);
									ahead.z = movement.k * 0.4f + *(real *)(data + 0x240);
									short projected = ai_rate_firing_line_proximity(&state->position, &direction, &ahead, NULL, 0);
									if ((projected > proximity ? projected : proximity) >= 1)
									{
										real dot = movement.k * offset.k + movement.j * offset.j + movement.i * offset.i;
										if (dot > (distance_squared < 0.25f ? 0.0f : 0.8660253882408142f))
										{
											*(bool *)(data + 0x3dd) = true;
											moving_toward = true;
										}
									}
								}
							}
						}
					}
					if (check_target && ai_rate_firing_line_proximity((point3f *)(data + 0x238), &target_direction, &state->position, NULL, 0) >= 2)
						*(bool *)(data + 0x3df) = true;
				}
			}
		}
		// Movement into player fire cancels the movement goal and holds the warning for one second.
		if (moving_toward)
		{
			actor_remember_firing_position(actor_index, *(s_reference *)(data + 0x418), true);
			actor_reset_movement_goal(actor_index);
			*(short *)(data + 0x3e2) = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
		}
		else if (*(short *)(data + 0x3e2) > 0)
			--*(short *)(data + 0x3e2);
		else
			*(bool *)(data + 0x3dd) = false;
		// Only player fire lines extend the shared 1.5-second timer, even for the other flags.
		if (nearby_player || moving_toward)
			*(short *)(data + 0x3e0) = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 1.5f);
		else if (*(short *)(data + 0x3e0) > 0)
			--*(short *)(data + 0x3e0);
		else
		{
			*(bool *)(data + 0x3dc) = false;
			*(bool *)(data + 0x3dd) = false;
			*(bool *)(data + 0x3de) = false;
			*(bool *)(data + 0x3df) = false;
		}
	}
	else
	{
		*(bool *)(data + 0x3de) = false;
		*(bool *)(data + 0x3dc) = false;
		*(bool *)(data + 0x3df) = false;
		*(bool *)(data + 0x3dd) = false;
		*(short *)(data + 0x3e2) = 0;
		*(short *)(data + 0x3e0) = 0;
	}
	if (actor->alert_state >= 2) actor->activity_mode = 4;
	else actor->activity_mode = actor->alert_state >= 1 ? 3 : 1;
}

// Checks whether the actor behind a prop meets the global threshold for base strength.
// @retail 0x2675b0
bool prop_has_strong_actor(long node_index)
{
	s_prop_node_view *node = prop_node_get(node_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	bool result = false;
	if (prop->actor_index != NONE)
		result = actor_has_high_base_strength(prop->actor_index);
	return result;
}

// Checks whether the unit behind a prop holds a weapon that meets the global strength threshold. The volatile
// pointer matches the original's code.
// @retail 0x267680
bool prop_has_powerful_weapon(long node_index)
{
	s_prop_node_view volatile *node = prop_node_get(node_index);
	long object_index = node->object_index;
	long type = ((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].type;
	bool result = false;
	if ((1 << type) & 3)
		result = unit_weapon_is_high_threat(object_index);
	return result;
}

// Checks whether the actor's unit holds a weapon that meets the strength threshold. The volatile pointer
// matches the original's code.
// @retail 0x2676d0
bool actor_has_powerful_weapon(long actor_index)
{
	s_actor_view volatile *actor = actor_get(actor_index);
	long object_index = actor->unit_index;
	bool result = false;
	if (object_index != NONE)
		result = unit_weapon_is_high_threat(object_index);
	return result;
}

// Estimates how much attention an enemy pays to the actor, from 0 to 1: 1 if it has just hit the actor,
// less the further it turns away, 0 if it is not clearly seen. The value rises at once and declines slowly.
// @retail 0x2672e0
void prop_update_enemy_attention(s_prop_tracking_view *view, s_prop_node_view const *node)
{
	s_prop_node_view const *const *node_reference = &node;
	if (view->enemy_attention > 1.0f)
		view->enemy_attention = 1.0f;
	real value = 1.0f;
	if (!view->is_recent_attacker)
	{
		if ((*node_reference)->visibility < 2 || view->facing_category == 4)
			value = 0.0f;
		else if (view->facing_category == 3)
			value = 0.3f;
		else if (view->facing_category == 2)
			value = 0.6f;
		else
			value = 0.8f;
	}
	if (!(value >= view->enemy_attention))
		value = value * (1.0f - 0.995f) + view->enemy_attention * 0.995f;
	view->enemy_attention = value;
}

PRIVATE inline s_prop_tracking_view *countdown_prop_view(s_prop_datum *node)
{
	s_prop_tracking_view *result = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking)
			result = &tracking->view;
	}
	return result;
}

// Advances the timers of a prop: the recent event, the time since death, the time since it hit the actor,
// which counts as recent for 1.5 seconds, and the time in sight.
// @retail 0x263670
void prop_ref_tick_timers(s_prop_datum *node)
{
	short *countdown = (short *)node->event_remaining_ticks;
	if (*countdown > 0)
	{
		--*countdown;
		if (*countdown == 0)
			node->recent_event_type = NONE;
	}
	s_actor_object_observation *state = prop_state_get_from_ref(node);
	s_prop_tracking_view *view = countdown_prop_view(node);
	if (state->has_depleted_body)
		++*(short *)((byte *)state + 0x5c);
	else
		*(short *)((byte *)state + 0x5c) = 0;
	if (view)
	{
		short *age = (short *)((byte *)view + 0x28);
		if (*age != NONE)
		{
			++*age;
			if ((real)*age * g_game_time_globals->rate >= 1.5f)
			{
				view->is_recent_attacker = false;
				*age = NONE;
			}
		}
		short *remaining = &view->lost_sight_grace_ticks;
		if (*remaining > 0)
			--*remaining;
		short *duration = (short *)view->visible_ticks;
		if (node->visual_detection_level >= 1)
		{
			if (*duration < 0x7fff)
				++*duration;
		}
		else
			*duration = 0;
	}
}

/* The object stores damage responses in a list of eight-byte entries. */
struct s_prop_object_links_view
{
	byte unknown00[0x10a];
	word unknown10a_0 : 2;
	word has_links : 1;
	word unknown10a_3 : 13;
	byte unknown10c[0x120 - 0x10c];
	short size;
	short offset;
};

struct s_prop_object_link
{
	byte unknown00[4];
	union
	{
		word packed_index;
		struct
		{
			word unknown04_0 : 3;
			word link_index : 13;
		};
	};
	byte unknown06[2];
};

// Checks whether a destroyed object has a damage response pending in one of its regions. output_index, if
// given, receives the ticks that are left of the first one, or NONE.
// @retail 0x2651e0
bool object_has_pending_region_damage(long object_index, short *output_index)
{
	s_prop_object_links_view *object = (s_prop_object_links_view *)((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	bool result = false;
	short index = NONE;
	if (TEST_FIELD_BIT(object->has_links))
	{
		long count = (dword)(long)object->size >> 3;
		s_prop_object_link *links = (s_prop_object_link *)((byte *)object + object->offset);
		index = 0x7fff;
		for (short i = 0; i < count; i++)
		{
			s_prop_object_link *link = &links[i];
			if ((link->packed_index & 0xfff8) > 0)
			{
				if (link->link_index < (word)index)
				{
					index = link->packed_index >> 3;
					result = true;
				}
				break;
			}
		}
	}
	short *output = output_index;
	if (output)
	{
		if (result)
			*output = index;
		else
			*output = NONE;
	}
	return result;
}

// Rates how directly a prop faces the actor: 0 within 7 degrees or with its line of aim passing within 0.5
// units, 1 within 25 degrees or 1.5 units, 2 within 60 degrees, 3 within 90, 4 facing away. direction points
// from the actor to the prop.
// @retail 0x264260
long prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance)
{
	real cosine = 0.0f - (direction->k * facing->k + direction->j * facing->j + direction->i * facing->i);
	real lateral;
	if (cosine <= 0.0f)
		lateral = 3.402823466e+38F;
	else if (cosine >= 1.0f)
		lateral = 0.0f;
	else
		lateral = (real)(sqrt(1.0f - cosine * cosine) * distance);

	if (cosine > 0.9925f || lateral < 0.5f)
		return 0;
	if (cosine > 0.9063f || lateral < 1.5f)
		return 1;
	if (cosine > 0.5f)
		return 2;
	if (cosine > 0.0f)
		return 3;
	return 4;
}

void *actor_get_character_situation_entry(long actor_index);

/* How fast a prop is noticed, by detection tier and level of perception: 0 never, 1 to 3 in the time that the
   character's situation settings give, 4 at once. */
short const g_actor_prop_notice_rate_table[4][4] =
{
	{0, 0, 1, 3},
	{0, 1, 2, 3},
	{0, 2, 3, 4},
	{0, 3, 4, 4}
};

struct s_prop_rate_definition
{
	byte unknown00[0x24];
	real durations[3];
};

// Returns the increase in notice progress per tick. The actor notices the prop at 1.
// With situation settings, allies, projectiles, vehicle props (type 4), props of type 8 and enemies riding
// in vehicles need just one tick. For other tracked types, perception level (type) runs from 0 to 3.
// @retail 0x2683f0
real actor_get_prop_notice_increment(long actor_index, long node_index, short type)
{
	real result = 0.0f;
	s_prop_rate_definition *definition = (s_prop_rate_definition *)actor_get_character_situation_entry(actor_index);
	if (definition)
	{
		s_prop_datum *node = prop_ref_get(node_index);
		switch (node->type)
		{
		case 2:
			result = 1.0f;
			break;
		case 3:
			result = 1.0f;
			break;
		case 4:
			result = 1.0f;
			break;
		case 8:
			result = 1.0f;
			break;
		case 1:
			if (prop_state_get_from_ref(node)->vehicle_index != NONE)
			{
				result = 1.0f;
				break;
			}
		case 5:
		case 6:
		case 7:
			switch (g_actor_prop_notice_rate_table[(short)actor_get_detection_tier(actor_index)][type])
			{
			case 0:
				break;
			case 1:
				result = definition->durations[0] > 0.0f ? g_game_time_globals->rate / definition->durations[0] : 1.0f;
				break;
			case 2:
				result = definition->durations[1] > 0.0f ? g_game_time_globals->rate / definition->durations[1] : 1.0f;
				break;
			case 3:
				result = definition->durations[2] > 0.0f ? g_game_time_globals->rate / definition->durations[2] : 1.0f;
				break;
			case 4:
				result = 1.0f;
				break;
			default:
				__assume(0);
			}
			break;
		}
	}
	return result;
}

static __forceinline long target_object(s_actor_view const *actor)
{
	return prop_ref_get(actor->prop_index)->object_index;
}

static inline void count_prop(char *count, bool test)
{
	if (test)
		++*count;
}

static inline long wait_in_ticks(long seconds)
{
	return g_game_time_globals->ticks_per_second * seconds;
}

static __forceinline void announce_player_unit(short type, long actor_index, short slot)
{
	long player_index = g_ai_player_records[slot].player_index;
	s_player_datum *player = (s_player_datum *)event_player_get(player_index);
	ai_dialogue_request_actor_line(type, actor_index, NULL, player->unit_index, NONE);
}

static inline long rounded_wait_in_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

static inline bool any_slot_chosen(s_actor_view const *actor)
{
	return actor->attention_player_index != NONE;
}

static inline bool slot_chosen(s_actor_view const *actor, short slot)
{
	return actor->attention_player_index == slot;
}

static __forceinline bool other_slot_chosen(s_actor_view const *actor, short slot)
{
	return any_slot_chosen(actor) && actor->attention_player_index != slot;
}

static inline void clear_player_counters(s_actor_view *actor)
{
	actor->player_attention_ticks = 0;
	*(short *)actor->player_attention_loss_ticks = 0;
}

static inline void reset_choice(s_actor_view *actor)
{
	clear_player_counters(actor);
	actor->attention_player_index = NONE;
}

static inline bool project_movement(vector3f *velocity, vector3f const *direction, real *component)
{
	if (!(vector3f_normalize_get_length(velocity) > 0.0f))
		return false;
	*component = dot3f(velocity, direction);
	return true;
}

// Counts enemies and nearby allies, records the greatest threat and picks the highest positive target
// score independently. Updates alertness, reacts to players staring and checks whether a player on foot
// is approaching the actor's vehicle.
// @retail 0x266640
void actor_assess_combat_situation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long strongest_node = NONE, best_node = NONE;
	byte *data = (byte *)actor;
	short best_level = 0;
	real strongest = 0.0f;
	memset(data + 0x324, 0, 0x10);
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_node_view *entry;
	while ((entry = actor_advance_contact_walk(&iterator)) != NULL)
	{
		s_prop_datum *node = (s_prop_datum *)entry;
		long index = iterator.index;
		s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);
		s_actor_object_observation *state = prop_state_get_from_ref(node);
		s_ai_prop *prop = prop_get(node->prop_index);
		if (node->state >= 1)
		{
			if (!view) continue;
			if (!prop_state_get_from_ref(node)->has_depleted_body)
			{
				short level = prop_update_threat_level(node);
				if (level > best_level)
				{
					best_level = level;
					best_node = index;
				}
				if (prop_get(node->prop_index)->is_hostile)
				{
					prop_update_enemy_attention(view, (s_prop_node_view *)node);
					prop_update_strength_advantage(actor_index, node, prop, view);
					count_prop((char *)(data + 0x325), node->visual_detection_level >= 1);
					++*(char *)(data + 0x324);
				}
				else if (node->type == 2)
				{
					s_slot_object_view *object = object_get(node->object_index);
					s_actor_view *other = object->actor_index == NONE ? NULL : actor_get(object->actor_index);
					bool close = false;
					bool very_close = false;
					if (node->distance < 8.0f) close = true;
					else if (*(bool *)((byte *)state + 0x62) && other &&
						actor->prop_index != NONE && other->prop_index != NONE &&
						target_object(actor) == target_object(other))
						close = true;
					if (view->visibility == 0 || view->visibility == 1)
						very_close = node->distance < 3.0f;
					count_prop((char *)(data + 0x326), close);
					count_prop((char *)(data + 0x327), very_close);
				}
			}
		}
		if (view && *(real *)((byte *)view + 0x3c) > strongest)
		{
			strongest_node = index;
			strongest = *(real *)((byte *)view + 0x3c);
		}
	}
	*(short *)(data + 0x328) = best_level;
	*(long *)(data + 0x32c) = best_node;
	if (strongest_node != actor->prop_index) actor_change_combat_focus(strongest_node, actor_index);
	actor_call_out_attacker(actor_index);
	*(bool *)(data + 0x340) = false;
	actor_update_alert_state(actor_index);
	// Below alert state 8, a stare triggers lines 0xa8 and 0xa9 after 3 and 15 seconds by default.
	// A shot within the last three seconds resets the stare timer.
	if (*(bool *)(data + 0x30c) && *(short *)(data + 0x310) >= 0 &&
		*(short *)(data + 0x310) < 2 && actor->alert_state < 8)
	{
		s_ai_player *player = &g_ai_player_records[*(short *)(data + 0x310)];
		if (player->last_shot_time <= 0 || game_time_clock_tick_count() - player->last_shot_time > wait_in_ticks(3))
		{
			short first = wait_in_ticks(3);
			short second = wait_in_ticks(15);
			real *settings = (real *)character_get_player_stare_delays(*(long *)(data + 0x54));
			if (settings)
			{
				first = (short)game_time_seconds_to_ticks(settings[0]);
				second = (short)game_time_seconds_to_ticks(settings[1]);
			}
			short elapsed = ++*(short *)(data + 0x30e);
			if (elapsed == first)
			{
				if (player->player_index != NONE)
					announce_player_unit(0xa8, actor_index, *(short *)(data + 0x310));
			}
			else if (elapsed == second && player->player_index != NONE)
				announce_player_unit(0xa9, actor_index, *(short *)(data + 0x310));
		}
		else *(short *)(data + 0x30e) = 0;
	}
	else *(short *)(data + 0x30e) = 0;
	if (actor->vehicle_index == NONE || actor->unit_index == NONE ||
		(actor->team != 1 && team_is_enemy(actor->team, 1)))
	{
		reset_choice(actor);
		return;
	}
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	byte const *vehicle_tag = g_tag_instances[vehicle->tag_index & 0xffff].bytes;
	if (*(short const *)(vehicle_tag + 0x1f0) != 0 &&
		*(short const *)(vehicle_tag + 0x1f0) != 1 &&
		*(short const *)(vehicle_tag + 0x1f0) != 4)
	{
		reset_choice(actor);
		return;
	}
	// In vehicles of type 0, 1 or 4, watch one player within 15 units. Beyond 3.5 units the player
	// must initially approach as well as face the actor. Within one unit, facing is optional.
	s_data_datum_iterator players;
	players.data = g_player_records;
	players.index = NONE;
	players.datum_index = NONE;
	while (data_datum_iterator_next(&players))
	{
		s_ai_player *player = NULL;
		long player_table_index = ai_player_index_get(players.datum_index);
		if (player_table_index != NONE)
			player = &g_ai_player_records[player_table_index];
		short player_slot = ai_player_index_get(players.datum_index);
		real score = 0.0f;
		long threshold = rounded_wait_in_ticks(2.0f);
		if (player && ((s_player_datum *)players.datum)->unit_index != NONE)
		{
			long unit_index = ((s_player_datum *)players.datum)->unit_index;
			if (other_slot_chosen(actor, player_slot)) continue;
			s_slot_object_view *unit = object_get(unit_index);
			if (*(short *)((byte *)unit + 0x1fc) == NONE)
			{
				real approach = 0.0f, facing = 0.0f;
				vector3f forward;
				object_get_forward(unit_index, &forward);
				point3f point;
				object_get_world_position(unit_index, &point);
				vector3f direction;
				vector3d_from_points3d(&point, &actor->position, &direction);
				real distance = vector3f_normalize_get_length(&direction);
				bool established = slot_chosen(actor, player_slot) && actor->player_attention_ticks > (short)threshold;
				bool retain = true;
				if (!(distance > 0.0f)) continue;
				bool visible = true;
				long reference = actor_resolve_object_prop(unit_index, actor_index, false);
				vector3f velocity = unit->velocity;
				vector3f relative;
				vector3d_from_points3d((point3f const *)&vehicle->velocity, (point3f const *)&unit->velocity, &relative);
				project_movement(&velocity, &direction, &approach);
				real relative_approach;
				if (project_movement(&relative, &direction, &relative_approach) && relative_approach > approach)
					approach = relative_approach;
				if (reference != NONE && prop_ref_get(reference)->visual_detection_level < 1)
					visible = false;
				if (distance < 15.0f)
				{
					if (visible)
					{
						facing = dot3f(&direction, &forward);
						if (facing > 0.8660253882408142f) score = (facing - 0.8660253882408142f) * 7.4641008377075195f;
						else if (distance < 1.0f) score = 1.0f;
						if (!established && distance > 3.5f && approach < 0.5f) score = 0.0f;
					}
					if (established)
					{
						if (distance < 2.5f) score += 1.0f;
						else if (!(distance > 3.5f))
						{
							real decrease = distance - 2.5f;
							if (decrease < 0.0f) decrease = 0.0f;
							score += 1.0f - decrease;
						}
						if (approach > 0.5f) score += 1.0f;
					}
				}
				// Losing interest ends attention immediately below two seconds of accumulated attention.
				// Otherwise the loss counter must exceed four seconds. Moving away doubles its rate,
				// and facing the actor at close range doubles the rate of attention gain.
				if (score > 0.0f)
				{
					if (other_slot_chosen(actor, player_slot)) continue;
					if (!any_slot_chosen(actor)) clear_player_counters(actor);
					else if (*(short *)(data + 0x320) > 0) *(short *)(data + 0x320) -= 2;
					actor->attention_player_index = player_slot;
				}
				else
				{
					if (!slot_chosen(actor, player_slot)) continue;
					++*(short *)(data + 0x320);
					if (approach < 0.0f) ++*(short *)(data + 0x320);
					if (*(short *)(data + 0x320) > rounded_wait_in_ticks(4.0f) || actor->player_attention_ticks < (short)threshold) retain = false;
				}
				if (slot_chosen(actor, player_slot))
				{
					++actor->player_attention_ticks;
					if (facing > 0.8660253882408142f && distance < 2.5f) ++actor->player_attention_ticks;
				}
				if (retain) continue;
			}
		}
		if (slot_chosen(actor, player_slot))
		{
			actor->attention_player_index = NONE;
			clear_player_counters(actor);
		}
	}
}

struct s_actor_object_sample;
bool swarm_sample_nearest_creature(long perception_index, point3f const *point, s_actor_object_sample *sample);

// Gets the place from which the actor perceives; for a swarm, that of the creature nearest to the given
// point.
// @retail 0x2641c0
bool __stdcall actor_get_perception_origin(long actor_index, s_actor_perception_origin *sample, point3f const *point)
{
    s_actor_view *actor = actor_get(actor_index);
    if (*((byte *)actor + 7) && *(long *)((byte *)actor + 0x1c) != NONE)
        return swarm_sample_nearest_creature(*(long *)((byte *)actor + 0x1c), point, (s_actor_object_sample *)sample);
    memcpy(sample, (byte *)actor + 0x22c, sizeof(*sample));
    return true;
}

// The pragma keeps the calls out of line to match the original's code.
#pragma inline_depth(0)
// Updates one prop at once, as perceived from the place that suits its last known position.
// @retail 0x264210
void actor_force_prop_update(long actor_index, long prop_ref_index)
{
    s_prop_datum *reference = (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * 0x3c);
    s_actor_perception_origin context;
    if (actor_get_perception_origin(actor_index, &context, &prop_state_get_from_ref(reference)->position))
        prop_ref_update_tracking(actor_index, prop_ref_index, &context, 0, true);
}
#pragma inline_depth(255)
