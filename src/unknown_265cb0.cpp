// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_265CB0.CPP: the props an actor knows (0x265cb0..) */

#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "props.h"
#include <math.h>
#include "unknown_26b230.h"
#include "object_markers.h"
#include "unknown_1fb7e0.h"
#include "object_queries.h"
#include "unknown_249e20.h"
#include "units.h"
#include "unknown_2729b0.h"
#include "data_array.h"
#include "unknown_25d020.h"
#include "vector_products.h"
#include <string.h>


point3f *function_b9dd0(long object_index, point3f *result);
long function_1469f0(real seconds);
long function_1e4a90(long index);
long function_25d810(long object_index, long actor_index, bool create);
void function_118e10(long object_index, point3f *point);
real function_20e190(long object_index);


struct s_object_motion_view
{
	point3f point;
	point3f center;
	byte unknown18[0xc];
	long location[2];
	vector3f velocity;
};

// @retail 0x2640c0
void function_2640c0(long object_index, s_object_motion_view *result)
{
	long const *object_reference = &object_index;
	s_slot_object_view *object = object_get(object_index);
	long root_index = NONE;
	for (long index = object_index; index != NONE; index = object_get(index)->parent_index)
		root_index = index;
	s_slot_object_view *root = object_get(root_index);
	function_b9dd0(object_index, &result->center);
	result->velocity = root->velocity;
	result->location[0] = *(long *)((byte *)root + 0x28);
	result->location[1] = *(long *)((byte *)root + 0x2c);
	if ((1 << object->type) & 3)
	{
		s_object_marker marker;
		function_b8d30(*object_reference, 0x4000095, &marker, 1, false);
		result->point = *(point3f *)((byte *)&marker + 0x60);
	}
	else if (object->type == 12)
		function_118e10(*object_reference, &result->point);
	else
		result->point = result->center;
}

// @retail 0x266540
void function_266540(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long index = *(long *)((byte *)actor + 0x338);
	if (index != NONE)
	{
		long object_index = actor->unknown018;
		if (object_index != NONE && *(char *)((byte *)actor + 0x324) >= 2)
		{
			s_prop_node *node = (s_prop_node *)prop_ref_get(index);
			s_type_76cf92 *prop = prop_get(node->prop_index);
			if (!prop->unknown35 && prop->unknown23 && *(real *)((byte *)prop + 0x2c) >= 2.0f)
			{
				s_type_f95cd3 *view = function_25d740(node);
				if (view->unknown14 != NONE && *(short *)view < 9 &&
					(real)(g_510c54->game_time - view->unknown14) > g_510c54->rate * 8.0f &&
					function_20e190(object_index) > 0.0f)
				{
					function_1fb7e0(0xb7, *actor_reference, NULL, node->object_index, NONE);
					prop->unknown35 = 1;
				}
			}
		}
	}
}

bool function_25d9b0(long prop_index);
bool function_1e2030(long actor_index);
void *function_1e4f90(long actor_index);
void *function_1e5240(long actor_index);
long function_1b9190(long object_index, long *rider_index);

// @retail 0x265d30
real __stdcall function_265d30(long actor_index, long prop_index)
{
	long const *actor_reference = &actor_index;
	long const *prop_reference = &prop_index;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *node = prop_ref_get(prop_index);
	s_type_76cf92 *prop = prop_get(node->prop_index);
	s_type_5cfb45 *state = function_25d690(node);
	s_type_f95cd3 *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_type_e5ff81 *tracking = tracking_get(node->tracking_index);
		if (tracking) view = &tracking->view;
	}
	if (*(bool *)((byte *)prop + 0x26) || !prop->unknown23 || node->state <= 0 ||
		(state->unknown5e && *(short *)((byte *)state + 0x5c) * g_510c54->rate >= 5.0f) ||
		object_get(node->object_index)->type == 15 || (node->type != 1 && node->type != 6))
		return 0.0f;
	short state_score = 0;
	short range_score = 0;
	real current_bonus = 0.0f;
	short special_score = 0;
	real view_bonus = 0.0f;
	real direction_bonus = 0.0f;
	if (actor->unknown007)
		range_score = 0;
	else if (function_25d9b0(*prop_reference))
		range_score = 0;
	else if (*(bool *)((byte *)actor + 0x269))
		range_score = *(long *)((byte *)actor + 0x26c) == state->unknown3c ? 10 : 0;
	else if (!function_1e2030(*actor_reference))
	{
		real minimum = 0.0f;
		byte *settings = (byte *)function_1e4f90(actor_index);
		if (settings) minimum = *(real *)(settings + 4);
		if (node->unknown28 < 1.0f && !(node->state == 3 && view && view->unknown88))
			range_score = 10;
		else if (state->unknown3c != NONE)
			range_score = 0;
		else if (state->unknown69 != *(bool *)((byte *)actor + 0x265))
			range_score = 10;
		else if (minimum > node->unknown28)
			range_score = 10;
	}
	else
	{
		byte *settings = (byte *)function_1e5240(actor_index);
		if (node->unknown28 < 1.0f && !(node->state == 3 && view && view->unknown88))
			range_score = 7;
		else if (settings)
		{
			real minimum = *(real *)(settings + 0x18);
			s_character_variant *variant = (s_character_variant *)function_272a00(actor_index);
			if (variant)
			{
				switch (function_272ad0(variant))
				{
				case 1: minimum = *(real *)(settings + 0x28); break;
				case 2: minimum = *(real *)(settings + 0x30); break;
				}
			}
			if (minimum > node->unknown28) range_score = 5;
			else if (*(real *)(settings + 0xc) > node->unknown28) range_score = 3;
		}
	}
	if (state->unknown5e) state_score = 1;
	else if (view && !actor->unknown007 && view->unknown2a) state_score = 6;
	else if (node->state >= 1)
	{
		if (actor->unknown007) state_score = 2;
		else if (view && (view->unknown06 == 0 || view->unknown06 == 1))
			state_score = state->unknown63 && view->unknown39 <= 1 ? 5 : 4;
		else if (node->state >= 3)
			state_score = !view || view->unknown88 ? 1 : 2;
		else state_score = 3;
	}
	if (*prop_reference == *(long *)((byte *)actor + 0x338) && actor->unknown086 >= 5 && !state->unknown5e)
		current_bonus = *(bool *)((byte *)actor + 0x354) ? 0.2f : 2.0f;
	if (state->unknown67) special_score = 10;
	if (view)
	{
		view_bonus = (real)(view->unknown60 * 0.3);
		if (view_bonus < 0.0f) view_bonus = 0.0f;
		else if (view_bonus > 3.0f) view_bonus = 3.0f;
	}
	real distance_bonus = 5.0f / (node->unknown28 * 0.1f + 1.0f);
	if (*(long *)((byte *)actor + 0x26c) != NONE && actor->unknown024 != NONE && !team_is_enemy(actor->unknown024, 1))
	{
		long rider_index;
		function_1b9190(*(long *)((byte *)actor + 0x26c), &rider_index);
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
bool function_11bf30(s_location const *location);

struct s_perception_origin_view
{
	point3f point;
	byte unknown0c[0xc];
	vector3f direction;
	s_location location;
};

// @retail 0x263ed0
short function_263ed0(long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode)
{
	s_location const *const *location_reference = &location;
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
		if (actor->unknown084 == 3)
			range *= 0.7f;
		else if (actor->unknown084 == 1)
			range *= 0.4f;
		if (*type_reference == 4)
			range *= 0.2f;
		else if (*type_reference == 1)
			range *= 0.45f;
		else if (*type_reference == 3)
			range *= 0.7f;
		if (function_11bf30(&origin->location) || function_11bf30(*location_reference))
			range *= 0.25f;
		if (*mode_reference != 0 && *mode_reference != 1)
			range *= 0.7f;
		if (range * range > distance_squared)
		{
			long cluster_a = origin->location.cluster_index;
			long cluster_b = location->cluster_index;
			s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_4e0348;
			if (!function_249c20(bsp, cluster_b, cluster_a))
			{
				real distance = function_249d60(bsp, cluster_b, cluster_a) * 1.3333333730697632f;
				real direct_distance = (real)sqrt(distance_squared);
				distance = distance > direct_distance ? distance : direct_distance;
				if (range > distance)
					result = 2 + (*type_reference >= 3);
			}
		}
	}
	return result;
}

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

// @retail 0x263d70
void function_263d70(long actor_index, real distance, real rate, real scale, real *secondary, real *primary)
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

// @retail 0x263740
void function_263740(long actor_index, vector3f const *direction, vector3f const *axis_a,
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
		function_263d70(actor_index, (real)fabs(atan2(components.j, components.i)), rate, scale, secondary, primary);
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
short __stdcall function_c8b80(long object_index, s_object_seat *seats, short maximum_count);
bool function_26d370(point3f const *point, vector3f const *direction, plane3f const *plane, real *distance);
real function_30bf0(vector3f *vector);

// The occupant's object is read straight from the object pool, as this file's other pool lookups are; through
// object_get the first seat cross's subtracted j-row product takes its two loads the other way round.
// @retail 0x263810
short function_263810(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short mode, bool use_facing, bool *out_of_range)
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
			if (endpoint && !actor->unknown007)
			{
				vector3f motion;
				vector3d_from_points3d(point, endpoint, &motion);
				if (length_sq3f(&motion) > 0.002500000176951289f)
				{
					plane3f plane;
					plane.n = *(vector3f *)((byte *)actor + 0x2c0);
					plane.d = origin->y * plane.n.j + origin->z * plane.n.k + origin->x * plane.n.i;
					real amount;
					if (function_26d370(point, &motion, &plane, &amount))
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
					if (!actor->unknown007 && use_facing)
					{
						function_263740(actor_index, &delta, (vector3f *)((byte *)actor + 0x2a8),
							(vector3f *)((byte *)actor + 0x2b4), (vector3f *)((byte *)actor + 0x2c0),
							range, scale, &secondary, &primary);
						long object_index = *(long *)((byte *)actor + 0x26c);
						if (object_index != NONE)
						{
							s_object_seat seats[64];
							short count = function_c8b80(object_index, seats, 64);
							for (short i = 0; i < count; ++i)
							{
								s_object_seat const *seat = &seats[i];
								long occupant = function_c8f60(seat->object_index, seat->seat_index);
								if (occupant != NONE)
								{
									s_slot_object_view *object = (s_slot_object_view *)((s_object_header_view *)g_4e0300->data)[occupant & 0xffff].object;
									if (object->player_index != NONE)
									{
										vector3f side, up;
										cross3f(g_4687b0, &object->unknown18c, &side);
										function_30bf0(&side);
										cross3f(&object->unknown18c, &side, &up);
										real a, b;
										function_263740(actor_index, &delta, &object->unknown18c, &side, &up, range, scale, &a, &b);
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

short const g_44ae3c[13] = { 1, 1, 2, 3, 4, 6, 7, 8, 8, 9, 9, 9, 9 };
short g_470fa4[4] = { 0, 0, 2, 3 };
short g_470fe0[3] = { 1, 2, 3 };

#define MAX(a, b) ((a) > (b) ? (a) : (b))

void *function_272a00(long actor_index);
bool function_1a8220(long index, short a, short b, long unknown, short c, short d, short e);

// @retail 0x2662f0
void function_2662f0(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(*actor_reference);
	short desired;
	long task_index = actor->unknown858;
	if (task_index != NONE)
	{
		byte *task = g_502408->data + (task_index & 0xffff) * 0xd4;
		if (*(short *)(task + 0x84) > 0)
		{
			desired = *(short *)(task + 0x84) - 1;
			*(long *)actor->unknown088 = 0;
			goto update;
		}
	}
	desired = g_44ae3c[actor->unknown328];
	{
		short clump_minimum = 1;
		short recent_minimum = 0;
		if (actor->unknown07c != NONE)
		{
			s_clump *group = (s_clump *)(g_502420->data + (actor->unknown07c & 0xffff) * 0x50);
			clump_minimum = g_470fa4[group->state];
		}
		if (actor->unknown26c == NONE && desired == 1 && actor->unknown086 == 0)
			desired = 0;
		if (actor->unknown358 > 0)
			recent_minimum = 2;
		desired = MAX(desired, MAX(clump_minimum, recent_minimum));
	}
	if (desired < 3)
	{
		if (actor->unknown086 > 3)
		{
			actor->unknown086 = 3;
			*(long *)actor->unknown088 = 0;
		}
		{
			byte *definition = NULL;
			if (actor->unknown030 != NONE)
			{
				byte *squad = g_51e9d8->data + (actor->unknown030 & 0xffff) * 0x98;
				definition = *(short *)(squad + 0x2a) != NONE ?
					*(byte **)((byte *)g_4e0350 + 0x244) + *(short *)(squad + 0x2a) * 0x7c : NULL;
			}
			if (definition && desired < *(short *)(definition + 0x28) - 1)
				desired = *(short *)(definition + 0x28) - 1;
			else
			{
				byte *variant = (byte *)function_272a00(*actor_reference);
				if (variant)
				{
					short level = g_470fe0[*(short *)(variant + 0x20)];
					if (actor->unknown086 >= level && desired < level)
						desired = level;
				}
			}
		}
		if (desired < actor->unknown086)
		{
			short timer = *(short *)actor->unknown088;
			desired = actor->unknown086;
			switch (actor->unknown086)
			{
			case 3:
				if (timer * g_510c54->rate >= 0.0f)
					desired = 2;
				else
					break;
			case 2:
				if (timer * g_510c54->rate >= 15.0f)
					desired = 1;
				break;
			}
		}
		else
			*(long *)actor->unknown088 = 0;
	}
	else
		*(long *)actor->unknown088 = 0;
update:
	if (actor->unknown086 != desired)
	{
		if (desired >= 3 && actor->unknown086 < 2)
			function_1a8220(*actor_reference, 7, 2, 3, 1, 42, 3);
		*(long *)actor->unknown088 = 0;
		actor->unknown086 = desired;
	}
	else
		++*(long *)actor->unknown088;
	if (actor->unknown086 >= 7)
		*(bool *)((byte *)actor + 0x8c) = true;
}

// @retail 0x263d30
long function_263d30(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;
	if (actor->unknown086 >= 3)
		result = 2;
	else
		result = actor->unknown084 >= 4;
	return result;
}

PRIVATE __forceinline s_type_f95cd3 *actor_tracked_prop_view(long prop_index)
{
	s_prop_node_view *node = prop_node_get(prop_index);
	s_type_f95cd3 *result = NULL;
	if (node->view_index != NONE)
	{
		byte *base = g_502414->data + (node->view_index & 0xffff) * sizeof(s_type_e5ff81);
		if (base)
			result = (s_type_f95cd3 *)(base + 0x70);
	}
	return result;
}

// @retail 0x265c30
void function_265c30(long prop_index, long actor_index, bool active)
{
	long const volatile *actor_reference = &actor_index;
	bool const *active_reference = &active;
	s_type_f95cd3 *view = actor_tracked_prop_view(prop_index);
	if (view)
	{
		if (*active_reference)
			view->unknown50 = g_510c54->game_time;
		else
			view->unknown50 = NONE;
		*(real *)((byte *)view + 0x3c) = function_265d30(*actor_reference, prop_index);
	}
}

// @retail 0x267770
void function_267770(long prop_index, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long previous = *(long *)((byte *)actor + 0x338);
	*(long *)((byte *)actor + 0x338) = prop_index;
	if (previous != NONE)
	{
		s_type_f95cd3 *view = actor_tracked_prop_view(previous);
		if (view) *(real *)((byte *)view + 0x3c) = function_265d30(*actor_reference, previous);
	}
	if (prop_index != NONE)
	{
		s_type_f95cd3 *view = actor_tracked_prop_view(prop_index);
		if (view) *(real *)((byte *)view + 0x3c) = function_265d30(*actor_reference, *(long *)((byte *)actor + 0x338));
	}
}

// @retail 0x267180
short function_267180(s_prop_datum *node)
{
	s_type_f95cd3 *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_type_e5ff81 *tracking = tracking_get(node->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	long result;
	short state = node->state;
	if (!state)
		result = 0;
	else if (node->type != 1 && node->type != 6)
		result = 0;
	else if (function_25d690(node)->unknown5e)
		result = 1;
	else if (view->unknown2a)
		result = 12;
	else if (state >= 1 && state <= 2)
	{
		result = 6;
		if (node->unknown27 >= 1)
		{
			if (node->unknown28 < 1.0f)
				result = 11;
			else
			{
				if (node->unknown28 < 12.0f)
					result = 7;
				char level = view->unknown39;
				if (level <= 2)
				{
					result = 8;
					if (function_25d690(node)->unknown63)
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
		if (view->unknown69)
			result = 2;
		else if (view->unknown88)
			result = 3;
		else if ((g_510c54->game_time - view->unknown10) * g_510c54->rate < 1.0f && *(short *)view >= 5)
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

// @retail 0x265cb0
void function_265cb0(long actor_index)
{
	s_actor_prop_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_prop_view_fields *view = prop_node_view(node);
		if (view)
			view->unknown3c = function_265d30(actor_index, iterator.index);
	}
}

// @retail 0x265bb0
void function_265bb0(long actor_index)
{
	s_actor_prop_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_type_f95cd3 *view = actor_tracked_prop_view(iterator.index);
		if (view)
		{
			view->unknown2a = false;
			*(short *)((byte *)view + 0x28) = NONE;
		}
	}
}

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

long function_1e4990(long index);

long function_1e1f20(long actor_index);
long function_cbd50(long unit_index, short weapon_index);

struct s_object_activity_flags
{
	byte unknown00[0x10a];
	word flag0 : 1;
	word flag1 : 1;
	word blocked : 1;
	word unused : 13;
};

/* the object's summed value: its actor's base (or, for a player, the settings' one), its seat's
   value, the tag values of the two objects looked up for it and, when the actor's flag 0x225 is
   set, the settings' second value */
// @retail 0x267370
real function_267370(long object_index)
{
	real result = 0.0f;
	if (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);
		byte *settings = NULL;
		if (((s_prop_threshold_table *)g_4e034c)->count > 0)
			settings = (byte *)((s_prop_threshold_table *)g_4e034c)->entries;
		if (!((bool)((s_object_activity_flags *)object)->blocked) && ((1 << object->type) & 3))
		{
			s_actor_view *actor = NULL;
			long actor_index = object->actor_index;
			if (actor_index != NONE)
				actor = actor_get(actor_index);
			long first;
			if (actor)
			{
				result = *(real *)((byte *)function_1e4990(actor->unknown054) + 8);
				first = function_1e1f20(actor_index);
			}
			else
			{
				first = function_cbd50(object_index, *(char *)((byte *)object + 0x212));
				if (object->player_index != NONE && settings)
					result = *(real *)(settings + 0x160);
			}
			long second = function_cbd50(object_index, *(char *)((byte *)object + 0x213));
			if (object->parent_index != NONE)
			{
				s_slot_object_view *parent = object_get(object->parent_index);
				if (parent->type == 1 && object->unknown1fc != NONE)
				{
					byte *tag = g_4e3b44[parent->tag_index & 0xffff].bytes;
					byte *seats = *(byte **)(tag + 0x1cc);
					result = *(real *)(seats + object->unknown1fc * 0xb0 + 0x38) + result;
				}
			}
			if (first != NONE)
				result = *(real *)(g_4e3b44[object_get(first)->tag_index & 0xffff].bytes + 0x238) + result;
			if (second != NONE)
				result = *(real *)(g_4e3b44[object_get(second)->tag_index & 0xffff].bytes + 0x238) + result;
			if (actor && actor->unknown225 && settings)
				result = *(real *)(settings + 0x164) + result;
		}
	}
	return result;
}

// @retail 0x267700
void function_267700(long actor_index, s_prop_datum *node, s_type_76cf92 *prop, s_type_f95cd3 *view)
{
	s_prop_datum *const *node_reference = &node;
	s_actor_view *actor = actor_get(actor_index);
	real value;
	if (prop->actor_index != NONE)
		value = *(real *)((byte *)actor_get(prop->actor_index) + 0x2cc);
	else
		value = function_267370((*node_reference)->object_index);
	value -= *(real *)((byte *)actor + 0x2cc);
	if (value < 0.0f)
		view->unknown60 = 0.0f;
	else
		view->unknown60 = value;
}

// Parameter order (point, direction, position, distance, unknown) is retail's: the callers' argument
// setup in 0x267c50 sets the NULL distance (ecx) before the address leas only with distance fourth,
// and with it 0x267c50 matches while this function still matches (found by MiniMax S and E, 11-10).
// @retail 0x267a80
short function_267a80(point3f const *point, vector3f const *direction, point3f const *position, real *distance, vector3f *unknown)
{
	long result = 0;
	vector3f *offset = (vector3f *)unknown;
	if (distance)
		*distance = 0.0f;
	if (offset)
		*offset = *g_4687a4;
	point2f planar = *(point2f const *)direction;
	real magnitude = (real)sqrt(planar.x * planar.x + planar.y * planar.y);
	if (fabs(magnitude) < 0.0001f)
		magnitude = 0.0f;
	else
	{
		real scale = 1.0f / magnitude;
		planar.x *= scale;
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

s_ai_player *ai_player_get(long player_index);
void function_cb7e0(long unit_index, vector3f *vector);
bool function_1e1e50(long actor_index, vector3f *direction);
void function_26be00(long actor_index, s_iterator *iterator);
real function_30bf0(vector3f *vector);

struct s_node_view;
s_node_view *function_26be30(s_iterator *iterator);

// @retail 0x267840
bool function_267840(long actor_index, long prop_index, vector3f *direction)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *node = prop_ref_get(prop_index);
	s_type_76cf92 *prop = prop_get(node->prop_index);
	s_type_5cfb45 *state = function_25d690(node);
	volatile bool result = false;
	if (!prop->unknown22)
	{
		if (prop->unknown25)
		{
			s_slot_object_view *object = object_get(*(long *)((byte *)prop + 8));
			s_ai_player *player;
			if (object->player_index != NONE && (player = ai_player_get(object->player_index)) != NULL)
			{
				if (state->unknown63)
					result = true;
				else
				{
					long now = g_510c54->game_time;
					real ticks = (real)g_510c54->field_2_3 * 2.5f;
					long rounded;
					__asm { fld ticks }
					__asm { fistp rounded }
					long elapsed = now - player->unknown0c;
					result = false;
					if (elapsed < rounded) result = true;
				}
				function_cb7e0(node->object_index, direction);
				if (!result && *(char *)((byte *)actor + 0x324) > 0)
				{
					s_iterator iterator;
					function_26be00(actor_index, &iterator);
					s_prop_datum *other;
					while ((other = (s_prop_datum *)function_26be30(&iterator)) != NULL)
					{
						if (other->state >= 1 && prop_get(other->prop_index)->unknown23)
						{
							s_type_5cfb45 *other_state = function_25d690(other);
							vector3f delta;
							vector3d_from_points3d(&state->position, &other_state->position, &delta);
							if (function_30bf0(&delta) > 0.0f &&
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
			result = function_1e1e50(prop->actor_index, direction);
	}
	else
		result = false;
	return result;
}

// @retail 0x267550
bool function_267550(long actor_index)
{
	byte *definition = (byte *)function_1e4990(actor_get(actor_index)->unknown054);
	bool result = false;
	if (definition && ((s_prop_threshold_table *)g_4e034c)->count > 0)
		result = *(real *)(definition + 8) >= ((s_prop_threshold_table *)g_4e034c)->entries->actor_threshold;
	return result;
}

struct s_equipped_object_view
{
	long tag_index;
	byte unknown004[0x212 - 4];
	char selected;
	byte unknown213[5];
	long objects[4];
};

/* The held-object lookup rereads the pool's data field. */

// @retail 0x2675f0
bool function_2675f0(long object_index)
{
	s_equipped_object_view *object = (s_equipped_object_view *)((s_object_header_view *)((s_record_pool volatile *)g_4e0300)->data)[object_index & 0xffff].object;
	long held_index = NONE;
	short selected = object->selected;
	if (selected != NONE)
		held_index = object->objects[selected];
	bool result = false;
	if (held_index != NONE && ((s_prop_threshold_table *)g_4e034c)->count > 0)
	{
		s_prop_thresholds *thresholds = ((s_prop_threshold_table *)g_4e034c)->entries;
		real held_value = *(real *)(g_4e3b44[((s_equipped_object_view *)((s_object_header_view *)((s_record_pool volatile *)g_4e0300)->data)[held_index & 0xffff].object)->tag_index & 0xffff].bytes + 0x238);
		result = thresholds->object_threshold <= held_value;
	}
	return result;
}

// Keep the prop lookup out of line in this accessor.
#pragma inline_depth(0)
// @retail 0x2684f0
short function_2684f0(s_actor_view *actor)
{
	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->prop_index);
		if (view)
			return view->unknown00;
	}
	return 0;
}
#pragma inline_depth(255)

long function_1e4a10(long index);
short actor_behavior_find_level(long owner_index, short type);
struct s_node_view;
s_node_view *function_26be30(s_iterator *iterator);
void function_1f86a0(long actor_index);
void function_262800(long actor_index, s_reference reference, bool unknown);

PRIVATE __forceinline long round_tick_count(real ticks)
{
	long result;
	__asm { fld ticks }
	__asm { fistp result }
	return result;
}

long function_146650(void);

// MiniMax S (11-10): retail's 0x267a80 takes (point, direction, position, distance, unknown); with that order this function
// matches and 0x267a80 still matches (its body matches under both orders, only the callers differ), but the change needs
// src/unknown_25fc30.cpp's declaration (line 73) and its two call sites (lines 1221, 1244), which is outside this lane - reported, not applied.
// MiniMax E (11-10): the parameter layout is retail's, confirmed from the compiled prologue of 0x267c50,
// which matches retail opcode for opcode (`mov ebx, [esp + 0x68]`, i.e. the single stack argument
// at [E+4], and the same `and ebp, 0xffff` / `imul ebp, 0x888` index math), so the one argument here is the
// same in both and nothing is blocked by the declaration.
// MiniMax E (11-10): no new form, no lower score (7). The NULL distance argument written as 0 instead
// of NULL compiles to the same code (7). The one remaining difference is where the `xor ecx, ecx` for
// that NULL distance is emitted: retail sets ECX before the local-address leas of EDI (and of EDX in the
// projected call), ours sets it last. Retail's order is the reverse of the argument order with the
// distance argument fourth, i.e. it matches 0x267a80 declared as (point, direction, position, distance,
// unknown); that is a parameter-order change, which is a banned form, so it is not applied here.
// score 7 (was 7): the five 12-byte homes now agree; only the argument setup at the three 0x267a80 calls
// differs: retail sets ECX (the NULL distance, `xor ecx, ecx`) before the local-address lea of EDI (and of EDX
// in the projected call), ours sets ECX last. Earlier note, from before the homes agreed: retail stacks
// movement, offset, ahead, target_direction and direction upward from esp+0x34, ours movement, offset,
// direction, ahead and target_direction, and the lea/xor order at the three 0x267a80 calls follows it.
// The direction and ahead homes are swapped: retail stacks movement, offset,
// ahead, target_direction and direction, ours movement, offset, direction, ahead and
// target_direction. Declaration order, scope, type, initialiser and extra source references all
// leave the homes as they are.
// Only three vector homes differ: retail stacks movement, offset, ahead,
// target_direction, direction upward from esp+0x34; ours movement, offset, direction, ahead,
// target_direction (12-byte slots; names and declaration places do not move them).
// Round 108 (a compile-only /FAs screen of this file gives exactly our homes): renaming direction
// five ways and moving the ahead, target_direction, direction, movement and offset declarations
// (seven places) leave the homes as they are, so local names do not order these slots here. A new
// one-use vector lands between offset and direction wherever its use is, and last when declared
// innermost; one more `&target_direction` anywhere puts it lowest. Real (fast): the 0x267840 result
// in a named bool 14; the target query nested under `if (check_target)` 14; the larger query result
// clamped by an if 314 (1934 bytes); the position through a named point pointer for ahead 14; the
// first query's arguments on one line 14; direction declared with target_direction 14.
// Tried, round 22 (fast, plain 14): `long ticks` with the decay after the if 99, with `real
// ticks` 384 (SSE conversion), `double ticks` 394 (qword constant); the volatile decay dropped
// 415; the shared real_to_long 170; the decay computed in each arm (kept: 26, the rounding is
// then filded straight from its slot); the game-time read through the existing getter (kept:
// 16, retail reads the time before the rounding); `>= 1 ? 3 : 1` for the last state (kept: 14),
// both states as one ternary 39, the outer ternary 36; vector names (direction, target, ahead
// renamed) 14 each; direction declared outside the loop, at the loop body's top, beside or
// before target_direction 14 each; ahead declared with movement 14; ahead through
// vector3f_add_scaled or real_point3d_set 16/16 (before the tail fix).
// Earlier (score 99, the old ticks form): ordinary pooled/clock reads with memset zero 178;
// projected-point loop 297; wide query results 318; named maximum 146; target-copy loop 141;
// ordinary-access common tick conversion 400; native point setter 146; activity lifetime 344;
// iterator rejection continue 146; elapsed interval 293; per-use prop lookup 119; shared
// dot/length/both 146/146/146; query output initialization omitted 347; prop read first 326;
// native fields 146; false-byte array memset 206; wide event results 371; wide target result
// 374; state per use 433; state eligibility snapshot 338; typed offset output 99; offset outer
// direction 99; offset blend before delta 99; offset outer query homes 99; branch decay result
// 398; delta before conversion 100; smoothing value samples 345; sampled early delta 389;
// native rounded count 99; stored width rounded count 396; branch decay late delta 394; sampled
// branch decay 402; ordinary conversion inline 373; branch exponent result 416; smoothed field
// 99; desired field 99; both fields 99; native position 393; native origin 383; both geometry
// inputs 431; prop record 99; field and geometry 431; interpolation product inputs 99; direct
// delta 99; direct blend 99; delta-first addition 99; direct pair 414; direct delta/addition 99;
// direct blend/addition 99; direct pair/addition 414; ticks ternary 99; rounding of a ternary
// 170; 0.25 first 99; negated test 103; a seconds-to-ticks helper for both or one arm 99; vector
// local names 99; vector declarations moved 99; native smoothing fields/cached clock/native byte
// flags, seven combinations 99/425/425/99/99/425/425/425; native target assignment 133; offset
// setter 101; both 135; projected-point aggregate 99; target/aggregate 133; offset/aggregate
// 101; all producers 135; read-only projected point 135; uninitialized difference/decay/blend
// entry declarations, all seven subsets, and with the rounded count at entry 99 each.
// Round 427 (old ticks form): exact quarter/player-window/hold clock products using double literals, seven
// subsets 423/256/425/133/424/257/426; all with the rounded-count name 426. Every signed-short
// product remains exactly representable. Original literals, count name and full body restored;
// hoisted clock conversion, joined count copy and geometry homes remain.
// Round 21 (lane 13): ahead as a copy of the position plus `+=` steps 209 (1974 bytes);
// real_point3d_set 14; vector3f_add_scaled 14; length_sq3f and dot3f for the two sums 14;
// offset zeroed by a chained assignment 18. A compile-only model of this file gives our exact
// homes: names, declaration order/scope and symbol count never move them; the slot order follows
// how many references each vector has (two fewer `&direction` uses give retail's order).
// Round 43 (per-arm decay form): target/movement/both library copies 14/14/14;
// target/movement/both vector setters 77/186/224; library target plus movement setter 186;
// target setter plus library movement 77. The setters disturb the scalar/geometry allocation;
// original producers restored. The three 12-byte home rotation and query setup remain.
// Round 60: a direction pointer at all three calls 14; a direction reference 14; a post-writer
// direction pointer at both queries 14; a pointer only at the first query 14; a target pointer 14;
// a movement pointer 14; an ahead pointer 14; an offset pointer 14. Every listing is identical;
// original executable body restored.
// Round 121 (lane 8): a compile-only frame screen ranks the 12-byte homes by references that survive to code: one more
// materialized target_direction read puts it above ahead, two above direction; two more ahead reads put it above
// direction; forwarded pointers, inline pointer helpers and reads a common subexpression removes do not count. Retail's
// order needs target and ahead each above direction. Real (fast): ahead from a position copy, then its fields, 197 (1972
// bytes; ahead's home right, the copy is not removed); target zeroed at its declaration 342 (1977); both 372 (1999);
// the ahead copy with a library copy of the target 197 (1972); an ahead pointer for the fields and the query 14.
// Round 65 (m3 lane 10, fast): target_direction copied field by field from the view 77 (1961 B, SSE copy); ahead as an
// aggregate initializer 14 (same code); offset zeroed by a chained assignment after its declaration 18; a state_position
// pointer for the three queries 125; an origin pointer for the actor position at all four uses 36. Permuter (600 s):
// its reduced image scores 248 against the full 14, nothing better in 49 tries.
// Round 63 (m3 lane 14, fast): the prop test as nested ifs 14; as an inverted test with `continue` 14; the movement test as
// nested ifs 14; the target query's result named in a nested if 14; the query's point/direction/position parameters not
// const 14; ahead a const aggregate 14. Compile-only frame screen, references dropped with liveness kept: without the
// first query's direction, ahead > direction > target; without the second's, direction > ahead > target (no change);
// without both, retail's ahead > target > direction. So the two query references do not weigh the same, and an unused
// or input-only vector shares target_direction's slot, so a new vector does not test a reference's weight. The direction
// output and first query references are what retail's order lacks.
// Round 144: actor-reference reads at entry/all behavior queries/final callback, then direct actor_index at the
// direction producer/iterator setup/movement callback, and split proximity/projected declarations: 14 each,
// identical listings. NOT kept: no allocation change; the original parameter observations and declarations restored.
// Round 139 (m3 lane 8; compile-only frame screen, exact for these homes, then fast): diagnostics with a dummy global in
// place of each direction reference: without the 0x267840 output direction is never written and shares
// target_direction's slot; without the first query ahead > direction > target; without the second no change; without
// both retail's ahead > target > direction. Extra target reads count the same outside the loop, at the loop top or
// deep inside (one passes ahead, two pass direction), so nesting does not weigh them; `(void)&x` counts nothing.
// Real (fast): `active = state->unknown63; if (!active)` (code differs) not built; ahead as a vector3f 14; the
// player lookup as nested ifs 14; offset declared before `active` 18; movement declared ahead of its test 14;
// target_direction declared at the function's top 14.
// Round 99 (m3 lane 12): the homes were weighted by the direction pointer escaping: 0x267840 passes it to
// 0x1e1e50, which read its own direction parameter through its address; with 0x1e1e50 writing `*direction`
// directly (still matched) the homes are retail's, 14 -> 7 (plain). A compile-only screen showed it: the
// homes follow whether 0x267840's two outgoing uses expose the pointer. Then (fast): 0x267a80's parameters
// reordered everywhere to (direction, position, distance, point, unknown) 167 (0x267a80 loses its match);
// actor_index read directly instead of through its address 7 (same code, kept); diagnostics only: the NULL
// distance through a local 7, direction as one-element storage behind a pointer 7, 0x267a80 defined after
// this function 7 (no change in the ECX order). Retail's other caller 0x25f290 sets ECX last, as ours does.
// Lane 7 r138 (11-09): MATCH, held: 0x267a80's parameters reordered to (point, direction, position, distance,
// unknown) everywhere (retail's second call sets up last-to-first under that order; 0x267a80 still matches).
// Held, not committed: it also moves the arguments on two call lines in 0x25f290 (contributor-finished,
// src/unknown_25fc30.cpp; its bytes unchanged, score 253), which needs that owner's OK.
// P395: Activity default after offset/after query/before direction/before state 11/52/16/46;
// corrected-home offset memset/chained zero/query-only output 71/11/275; activity default at state test 29.
// NOT kept: no exact setup repair; original complete body restored.
// Round 145 (m3 lane 8, fast with 0x267a80, which stays matched): the three calls through a forceinline wrapper that
// supplies the NULL distance, its parameters (point, direction, position, offset) 7; the wrapper taking the distance as
// well, in the orders (point, direction, position, offset, distance), (point, direction, position, distance, offset),
// (point, direction, distance, position, offset) and (direction, distance, point, position, offset) 7 each: all five
// the same code, so the setup follows 0x267a80's own declared order, not an inlined caller's. HELD as before
// (lane 7 r138's reorder matches; BLOCKED-BY the two call lines in the contributor's 0x25f290, which m3_owner.py
// still reports as contributor code).
// Round 82 (m3 lane 1, fast = plain 7): the NULL arguments as typed zero casts 7; a file-level const null pointer for the
// distance 7; 0x267a80's parameters all top-level const 7; 0x267a80 writing through `unknown` with no offset alias local 7
// (0x267a80 still matches); the actor position as the typed field at the two calls and the three ahead sums 7. Same code
// each time: only the held parameter reorder (lane 7 r138) moves the ECX setup.
// @retail 0x267c50
void function_267c50(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	byte *data = (byte *)actor;
	*(real *)(data + 0x3d4) = 0.0f;
	short level = *(short *)(data + 0x328);
	s_prop_threshold_table *table = (s_prop_threshold_table *)g_4e034c;
	if (table && table->count > 0)
	{
		byte *values = (byte *)table->entries;
		if (level >= 12)
		{
			real threshold_a = 0.25f, threshold_b = 0.25f;
			byte *settings = (byte *)function_1e4a10(actor->unknown054);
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
		decay = expf(-0.6931471824645996f / round_tick_count((real)g_510c54->field_2_3 * 0.25f));
	else
		decay = expf(-0.6931471824645996f / round_tick_count((real)g_510c54->field_2_3));
	real difference = *(real *)(data + 0x3d4) - *(real *)(data + 0x3d8);
	real blend = 1.0f - decay;
	*(real *)(data + 0x3d8) += difference * blend;
	if (actor->unknown024 != NONE && !team_is_enemy(actor->unknown024, 1) &&
		*(long *)(data + 0x26c) == NONE && !*(bool *)(data + 0x225) && actor->unknown858 == NONE &&
		actor_behavior_find_level(actor_index, 0x38) == NONE && actor_behavior_find_level(actor_index, 0x10) == NONE &&
		actor_behavior_find_level(actor_index, 0x11) == NONE)
	{
		bool moving_toward = false, nearby_player = false;
		bool check_target = function_2684f0(actor) > 6;
		vector3f target_direction;
		if (check_target)
		{
			s_type_f95cd3 *view = function_25d700(*(long *)(data + 0x338));
			if (view) target_direction = *(vector3f *)((byte *)view + 0x2c);
		}
		if (actor->unknown086 > 5)
		{
			s_iterator iterator;
			function_26be00(actor_index, &iterator);
			s_prop_datum *node;
			while ((node = (s_prop_datum *)function_26be30(&iterator)) != NULL)
			{
				s_type_5cfb45 *state = function_25d690(node);
				if (!prop_get(node->prop_index)->unknown23 && !function_25d690(node)->unknown5e &&
					!prop_get(node->prop_index)->unknown22 &&
					(prop_get(node->prop_index)->unknown25 || state->unknown3c == NONE))
				{
					vector3f direction;
					if (function_267840(actor_index, iterator.index, &direction))
					{
						bool active = false;
						vector3f offset = {0.0f, 0.0f, 0.0f};
						short proximity = function_267a80(&state->position, &direction,
							(point3f *)(data + 0x238), NULL, &offset);
						if (proximity >= 1)
						{
							*(bool *)(data + 0x3de) = true;
							if (prop_get(node->prop_index)->unknown25)
							{
								*(bool *)(data + 0x3dc) = true;
								nearby_player = true;
							}
						}
						if (state->unknown63) active = true;
						else
						{
							long player_index = object_get(node->object_index)->player_index;
							s_ai_player *player;
							if (player_index != NONE && (player = ai_player_get(player_index)) != NULL)
								active = function_146650() - player->unknown0c < round_tick_count((real)g_510c54->field_2_3 * 2.5f);
						}
						if (prop_get(node->prop_index)->unknown25 && active)
						{
							real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
							if (distance_squared < 1.0f && *(bool *)(data + 0x5d0))
							{
								vector3f movement = *(vector3f *)(data + 0x5ec);
								if (function_30bf0(&movement) > 0.0f)
								{
									point3f ahead;
									ahead.x = movement.i * 0.4f + *(real *)(data + 0x238);
									ahead.y = movement.j * 0.4f + *(real *)(data + 0x23c);
									ahead.z = movement.k * 0.4f + *(real *)(data + 0x240);
									short projected = function_267a80(&state->position, &direction, &ahead, NULL, 0);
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
					if (check_target && function_267a80((point3f *)(data + 0x238), &target_direction, &state->position, NULL, 0) >= 2)
						*(bool *)(data + 0x3df) = true;
				}
			}
		}
		if (moving_toward)
		{
			function_262800(actor_index, *(s_reference *)(data + 0x418), true);
			function_1f86a0(actor_index);
			*(short *)(data + 0x3e2) = (short)round_tick_count((real)g_510c54->field_2_3);
		}
		else if (*(short *)(data + 0x3e2) > 0)
			--*(short *)(data + 0x3e2);
		else
			*(bool *)(data + 0x3dd) = false;
		if (nearby_player || moving_toward)
			*(short *)(data + 0x3e0) = (short)round_tick_count((real)g_510c54->field_2_3 * 1.5f);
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
	if (actor->unknown086 >= 2) actor->unknown084 = 4;
	else actor->unknown084 = actor->unknown086 >= 1 ? 3 : 1;
}

// @retail 0x2675b0
bool function_2675b0(long node_index)
{
	s_prop_node_view *node = prop_node_get(node_index);
	s_type_76cf92 *prop = prop_get(node->unknown08);
	bool result = false;
	if (prop->actor_index != NONE)
		result = function_267550(prop->actor_index);
	return result;
}

/* These wrappers read the handle after resolving the complete record address. */
// @retail 0x267680
bool function_267680(long node_index)
{
	s_prop_node_view volatile *node = prop_node_get(node_index);
	long object_index = node->object_index;
	long type = ((s_object_header_view *)g_4e0300->data)[object_index & 0xffff].type;
	bool result = false;
	if ((1 << type) & 3)
		result = function_2675f0(object_index);
	return result;
}

// @retail 0x2676d0
bool function_2676d0(long actor_index)
{
	s_actor_view volatile *actor = actor_get(actor_index);
	long object_index = actor->unknown018;
	bool result = false;
	if (object_index != NONE)
		result = function_2675f0(object_index);
	return result;
}

// @retail 0x2672e0
void function_2672e0(s_type_f95cd3 *view, s_prop_node_view const *node)
{
	s_prop_node_view const *const *node_reference = &node;
	if (view->unknown54 > 1.0f)
		view->unknown54 = 1.0f;
	real value = 1.0f;
	if (!view->unknown2a)
	{
		if ((*node_reference)->unknown27 < 2 || view->unknown39 == 4)
			value = 0.0f;
		else if (view->unknown39 == 3)
			value = 0.3f;
		else if (view->unknown39 == 2)
			value = 0.6f;
		else
			value = 0.8f;
	}
	if (!(value >= view->unknown54))
		value = value * (1.0f - 0.995f) + view->unknown54 * 0.995f;
	view->unknown54 = value;
}


PRIVATE inline s_type_f95cd3 *countdown_prop_view(s_prop_datum *node)
{
	s_type_f95cd3 *result = NULL;
	if (node->tracking_index != NONE)
	{
		s_type_e5ff81 *tracking = tracking_get(node->tracking_index);
		if (tracking)
			result = &tracking->view;
	}
	return result;
}

// @retail 0x263670
void function_263670(s_prop_datum *node)
{
	short *countdown = (short *)node->unknown1e;
	if (*countdown > 0)
	{
		--*countdown;
		if (*countdown == 0)
			node->unknown1c = NONE;
	}
	s_type_5cfb45 *state = function_25d690(node);
	s_type_f95cd3 *view = countdown_prop_view(node);
	if (state->unknown5e)
		++*(short *)((byte *)state + 0x5c);
	else
		*(short *)((byte *)state + 0x5c) = 0;
	if (view)
	{
		short *age = (short *)((byte *)view + 0x28);
		if (*age != NONE)
		{
			++*age;
			if ((real)*age * g_510c54->rate >= 1.5f)
			{
				view->unknown2a = false;
				*age = NONE;
			}
		}
		short *remaining = (short *)view->unknowna0;
		if (*remaining > 0)
			--*remaining;
		short *duration = (short *)view->unknown08;
		if (node->unknown27 >= 1)
		{
			if (*duration < 0x7fff)
				++*duration;
		}
		else
			*duration = 0;
	}
}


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

/* The optional output pointer stays on the stack until the scan is complete. */
// @retail 0x2651e0
bool function_2651e0(long object_index, short *volatile output_index)
{
	s_prop_object_links_view *object = (s_prop_object_links_view *)((s_object_header_view *)g_4e0300->data)[object_index & 0xffff].object;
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


// @retail 0x264260
long function_264260(vector3f const *direction, vector3f const *facing, real distance)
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

short const g_44ae58[4][4] =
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

// @retail 0x2683f0
real function_2683f0(long actor_index, long node_index, short type)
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
			if (function_25d690(node)->unknown3c != NONE)
			{
				result = 1.0f;
				break;
			}
		case 5:
		case 6:
		case 7:
			switch (g_44ae58[(short)function_263d30(actor_index)][type])
			{
			case 0:
				break;
			case 1:
				result = definition->durations[0] > 0.0f ? g_510c54->rate / definition->durations[0] : 1.0f;
				break;
			case 2:
				result = definition->durations[1] > 0.0f ? g_510c54->rate / definition->durations[1] : 1.0f;
				break;
			case 3:
				result = definition->durations[2] > 0.0f ? g_510c54->rate / definition->durations[2] : 1.0f;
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

// score 82 (was 149; 158 before GB r79; 168 before lane 2 r119): The 0x80 frame agrees. Left: the contact head's base/index order (+0x5c), the players iterator and loop-1 search (BLOCKED-BY 0x1c8180's /Ob1 file), and the 16 dot3f component-order rows (i,k,j vs k,j,i).
// Earlier stacked line, merged: 158 (was 158; 168 earlier): The 0x80 frame agrees. The contact head reverses the base and index in its address.
// M3 lane 6 r223 (h2m fast with 0x26be00/0x26be30/0x25d690/0x25d740/0x25d810, all MATCH; control 158): 0x26be00 is now
// this machine's and its file is open, so its lookup was respelled there: `(index & 0xffff) * size + data` 158, the
// multiply by a signed 0x888 158 (both the same code here and 0x26be00 still matches), `(word)index * size` 697 (0x26be00
// 7); diagnostic, restored at once: the actor lookup here written with its operands swapped 158 (same code). The head's
// `[eax + ecx + 0x58]` follows neither spelling (retail's own 0x26be00 body and 0x263210 use `[offset + data]` too).
// The positive arm with the NONE case first 164 (the NONE arm then precedes the slot test; retail keeps it after the
// arm's closing jump and cross-jumps it back to the count store); the count read into a `short` used for the test and
// the decrement 158 (same code). Reading: the velocity dot after the velocity normalize folds the direction in both
// builds; only after the relative normalize does retail load it into XMM1-XMM3, which earlier diagnostics reproduced
// only with the direction escaped and that call opaque, so the lead is 0x30bf0's whole-program summary (BLOCKED-BY 0x30bf0).
// Earlier stacked line, merged: 158 (was 158; 168 before lane 2 r119): The 0x80 frame agrees. The contact head reverses the base and index in its address.
// MiniMax I (11-19): no new form, no lower score (168): the first difference is still the inlined 0x26be00's head load, whose
// base and index are chosen inside that callee's own source in a file this lane may not edit; the object table's pointer still
// takes ECX where retail keeps EAX, and the player search further down still keeps its counters in other registers.
// MiniMax H (11-18): no new form, no lower score (168): the 0x80 frame agrees, but the first iterator load still
// encodes its address with the base and the index the other way round, the object table's pointer still takes ECX where
// retail keeps EAX, and the player search further down still reads another global and keeps its counters in other
// registers.
// Earlier measurement 158 (was 158): the 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding;
// Earlier measurement 158 (was 158; 168 before lane 2 r119): the 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding;
// Earlier measurement 158 (was 168): the 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding;
// the players iterator loads its table into ECX (retail EAX) and the direction is not held in XMM1..XMM3 across the two dots.
// Earlier first lines: 158 (was 168); 168 (was 168): r200 unchanged.
// MiniMax A (11-20): no new form, no lower score (168): the 0x80 frame agrees and the first difference is still the contact head's reversed base and index in the address encoding (ours `[eax + ecx + 0x58]`, retail `[ecx + eax + 0x58]`), which comes from the inlined 0x26be00's `object->value58` read of the clump table - that helper lives in src/unknown_26bda0.cpp, so the roles cannot be changed from this file; the rest of the gap is the players iterator's table pointer, which retail loads into EAX and stores at once (a five-byte load against this build's six-byte one into ECX, which moves the loop pad and every row after it), and the per-case scratch rotations; the two NONE stores in the other order measure 170 and the two player searches merged into one 829, so the two separate searches and the store order are retail's.
// Earlier at 168 (was 168): r200 unchanged. The 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding.
// Earlier first line (merged into the note above): 168 (was 168): r200 unchanged. The 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding.
// Earlier stacked line, merged here: 168 (was 168): r200 unchanged. The 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding.
// Earlier measurement 168 (was 168): r200 unchanged. The 0x80 frame agrees. The contact head still has the base and index reversed in its address encoding.
// M3 lane 8 r189 (fast with 0x26be00/0x26be30/0x25d690/0x25d740, all MATCH; control 168): the first difference is the
// inlined 0x26be00, whose head load retail addresses as [table + slot offset + 0x58] and ours as [offset + table + 0x58]
// (the slot offset is shared with the actor lookup). Forms: the byte alias `data` dropped for `(byte *)actor` 168; the
// alias taken from actor_get with the actor cast from it 168; the clear through `(byte *)actor + 0x324` 168; the level
// and strongest declared after the clear 171; the iterator declared before the actor lookup 168; the actor lookup after
// the other locals' initialisers 180 (first difference +0x7).
// One decoded actor slot for both lookups, long/word with the iterator helper 168/695 and with the typed actor accessor 168/695.
// Named clear destination, with the typed head read, and with typed summary fields 168/168/168. Chained selections 170.
// Earlier 168 (was 168): retail's 2880-byte extent. The first iterator load reverses the address operands.
// The players iterator's table pointer loads into ECX where retail
// uses EAX and stores it at once (one extra pad line after it); the search shape; the facing and relative dots keep the
// direction in memory where retail holds j, k, i in xmm2, xmm1, xmm3 across both dots after the last normalize; the scoring
// block's established/visible layout. Round 64, fast, masked aligned in brackets (start 194 [66]): the block entered on
// `visible || established` with one shared score test 171 [66], kept; the zeros before the clear 168 [64], kept; the prop
// iterator through 0x26be00/0x26be30 and the view through 0x25d740, same code, kept. Not kept: rejection flag + zeros +
// player NULL first + long second counter 377 [24] at 2882 bytes (the flag is match-only; every structural block is then
// retail's and the score stays up only through the iterator's extra pad line); same without the flag, score test in both
// arms 391 [32], with `!(distance > 3.5f)` 386 [29]; established-first block 320 [52]; `visible || established` after the
// facing block 383 [45]; `established || (visible && ...)` 258-336 [63-72]; slot store in both positive arms 390 [24]; arms
// swapped 377 [25]; vehicle index or definition pointer named 377 [24]; long vehicle type 383; reset stores reordered or
// chained 377-379; iterator stores reordered 378/379; pool local 377; a NULL datum store 236 at 2888 bytes (extra store, not
// retail's). Diagnostics, reverted: a dead read beside the vehicle lookup puts the table pointer in EAX at 2880 bytes (247
// [43]); two beside the iterator also do; one gives EDX: the iterator's register is a rotation step, not its statements.
// MiniMax S (11-10): no new form, no lower score (168); the players iterator's table pointer still loads into ECX where retail
// uses EAX, and the entry loop's index compare and the iterator's setup still differ.
// Earlier first line: 194, was 194: frame 0x80 and the forward/relative blocks now agree; the established and
// visible flags take each other's stack bytes, the facing/scoring block keeps the direction in memory
// where retail keeps it in xmm1-3, and the entry's second actor lookup indexes [eax+ecx] for [ecx+eax].
// Earlier first line: 502, was 502: Frame 0x84/0x80 and selection/iterator/scoring homes remain.
// Earlier status 502, was 502: frame 0x84 versus 0x80, selection/iterator and transform/scoring homes differ.
// the prop walk now uses the file's prop iterator (retail's unrotated walk with
// the cursor at 0x3c and the current index at 0x38) and reads the actor index from its slot; the
// frame is 0x84 against 0x80 since the visible flag became a stack byte, and the result/level slots,
// the forward transform (retail if/else straight from the unit) and the scoring block differ.
// Round 152: iterator 669 fast; NONE results before the actor lookup 666 fast, right after it 656
// fast (673 plain); short best level 604; matching-object arm as a branch 584; forward if/else read
// from the unit 775 (frame 0x74); retain set before the distance test and visible defaulted true
// and cleared 564 (kept); visible alone 572.
// Earlier: Frame 0x7c/0x80, sentinel/link homes and conversion expansion remain.
// Earlier 684 (was 684): frame 0x7c versus 0x80; sentinel homes, loop header and tick calls differ.
// frame 0x7c versus 0x80; saved links and conversion expansion remain.
// frame 0x7c versus 0x80; sentinel homes, loop header and tick calls differ.
// Frame 0x7c versus 0x80; sentinel/link homes and expanded tick conversions
// remain. Pointer player-table walk 685; forward library copy 684; velocity library copy 684;
// parallel matrix pair sums 684; native actor fields 684 (calibrated fast).
// Earlier: frame 0x7c versus 0x80; sentinel homes, loop header and tick calls differ.
// frame 0x7c versus 0x80; saved link/predicate homes and expanded conversion calls remain.
// Conditional facing 731; wide best level 701; direct parameter 701; shared difference 705;
// wide retention 704; live relative inputs 695; native velocity copy 695; early defaults 755;
// phase defaults 752.
// Round 156: depth zero 937; depth one 695; shared player lookup 702;
// retained actor lookup 723; separate missing-view guard 696 (plain scores).
// word threshold 712; byte conditions 712; both 712; geometry names 712 (reduced);
// direct transformed output 700 reduced, 715 plain; entry cursor advance 708 reduced, 726 plain.
// j93: Frame 0x7c/0x80, saved-link homes and conversion expansion remain; helper declaration restored.
// shared tracking view 695; shared player lookup 724; very close result 719; native player search indices 702;
// notification counter view 695; level helper inline 717.
// Frame, saved-link homes and expanded tick conversions remain.
// selection names 695; cached state test 707; post-clear results 684;
// direct score result 695; direct retention result 705 (plain).
// Frame 0x7c/0x80, saved links and expanded conversions remain. Single player search 706; point phase 684; relative initializer 684; selection scope 684; long vehicle kind 684 (plain; ordinary actor reads in all).
// Frame/saved links and conversion expansion remain. Native iterator 702; live elapsed field 684; long contact result 694 (frame 0x80); direction library copy 684; shared reset 699; native best level 707 (plain).
// Word level with long established/plus long player slot/long visible/long retain/
// long established and visible 696/724/706/706/699; recovered-frame early selection
// defaults 684, early successor cursor 712, scalar-first strongest comparison 696 (calibrated fast).
// Matrix component loop 721; direction component loop 711; relative component loop 696; traversal-scope contact handle 702; traversal-scope tick threshold 702 (fast control 702); relative loop 714 plain, rejected.
// Earlier 684 (was 695): Frame, saved-link homes and expanded tick conversions remain.
// Earlier 684 (was 684): Frame 0x7c/0x80, saved links and expanded conversions remain. Single player search 706; point phase 684; relative initializer 684; selection scope 684; long vehicle kind 684 (plain; ordinary actor reads in all).
// Earlier 684 (was 684): Frame/saved links and conversion expansion remain. Native iterator 702; live elapsed field 684; long contact result 694 (frame 0x80); direction library copy 684; shared reset 699; native best level 707 (plain).
// Round 112: Long visible 683 (one-point gain dropped); long positive 710; long close 727; long
// very-close 699; combined state/view guard 705; ordinary actor input in all.
// Independent pre-clear best/strongest/both/strength/best-strength/strongest-strength/all-three/level results 695/685/685/684/695/685/685/695 (calibrated fast).
// Original result lifetimes restored; frame 0x7c/0x80, saved links and expanded conversions remain.
// Round 150: wide maximum 739; long queried level 684; both 739; sentinel declaration order 684; shared relative difference 692; nested maximum guards 684; direct proximity result 711; wide maximum with sentinel order 739 (calibrated fast).
// Round 155: native field references (alias-free), then notification fields at uses: selection 684; elapsed 684; selection elapsed 684; grace 684; selection grace 684; elapsed grace 684; selection elapsed grace 684; notification fields at uses 682. All restored.
// Native cursor/selection/all datum handles 684/684/684; existing prop receiver 707;
// single strength observation 685; all handles with prop/strength/both 707/685/732.
// Original complete body and all inherited input/helper declarations restored.
// Round 212: Common notice dispatch with short/word/long/dword selected event 734 each;
// player admission shared before selection 711 each. Frame 0x7c remains; original calls restored.
// Round 376: Native transform pointer/value 684/774; all nine row products with
// raw/pointer/value receivers 684/684/774; direct output with native pointer/value/value-and-
// products 717/724/724. Calibrated fast; original body restored.
// Round 140: Sequential absolute/relative velocity workspace with parent observation/shared player
// ordinal/native established interactions 701/701/701/701/683/683/683/683; native visible/positive/retain
// combinations and full-width player slot on that graph 682/704/682/707/685/707/710/706. Best 682 gains only
// two, frame 0x74 versus 0x80; all original vectors, observations, result widths, ordinal lifetimes and input
// access restored.
// Round 354: shared dot at absolute/relative/facing/absolute-relative/absolute-facing/relative-facing/all
// scoring sites 684 each; all with native signed-word maximum 707. Original complete body restored.
// Native-word established/visible, positive, both, retain, pair-retain, positive-retain,
// all scoring, all six predicates 699/711/728/684/703/715/732/751 (calibrated fast).
// Word established/visible separately 694/685; pair with short best level/early
// sentinels 700/700. Established word recovers frame 0x80, but all gains fail; restored.
// Round 166: late visibility/derived retention/both/later established 577/572/567/564;
// visibility+established/retention+established/all/all with long visibility 577/572/563/560.
// Combined predicates recover frame 0x80, first +0x3b. On that graph: reversed results 559,
// wide level 647, live iterator index 560, reversed+live 559, reversed+wide 646,
// wide+live 647, all 646, all with early constants 655. Early constants alone/reversed
// 568/568. Best five-point gain is below the gate; original body and parameter access restored.
// Round 228: Independent first-search table ordinal, NONE/bounded induction, long/short
// result and conditional/guarded pointer selection 552/549/552/548/536/538/555/551.
// Guarded long ordinal with ordinary actor input also 536, plain confirmed at retail
// 2880 bytes; retained without the parameter-address alias. First frame remains 0x84/0x80,
// selection/iterator homes, forward transform and scoring allocation still differ.
// DH round 230: On the independent-ordinal graph, long established/visible/retain/pair-established-visible/
// pair-established-retain/pair-visible-retain/all predicates 577/579/550/583/567/579/603;
// all with reversed selection declarations 604. Restored; frame 0x84/0x80 and native result homes remain.
// Round 399: independent-search graph, word first/second/both counters 533/530/530;
// long second result 577; word first result with long second 575, with word second
// counter 528 (kept); word counters/first result with long/byte second result 580/639.
// Calibrated preview; first result stays in -1..1 and each bounded counter in 0..2.
// Frame remains 0x84/0x80; selection/iterator, forward and scoring homes differ.
// DH round 232: On the retained ordinal graph, unsigned ordinal, native word threshold,
// both, per-use iterator index, index/ordinal, index/threshold, all, and all with the first-pass
// workspace scoped each score 536 in the calibrated image. Frame 0x84/0x80 and selection/
// iterator/transform/scoring homes remain; complete original executable body restored.
// DH round 239: Contact/player iterator and saved contact-state name subsets each
// 528; all three with reversed independent selection declarations 529. Calibrated
// image; original iterator/state names and complete body restored, frame still 0x84/0x80.
// DH round 252: Independent repeated player handle/datum observations and direct current-contact result,
// all seven subsets, then all with completed selection scope
// 528/528/528/528/528/528/528/528. Original complete executable body restored.
// Existing transform/relative/both complete setters 528/528/528; safe in-place transform
// 705 (frame 0x74), with relative/point/both 705/712/708; native transform initializer with
// relative and point producers 528. All vector producers restored; frame and saved homes remain.
// Round 426: complete transform rows/scoring dots/both accumulated 529/528/529; shared
// final positive-score producer alone/with rows/with dots/with both 502/503/502/503;
// all with native byte positive 503. Keep only the shared positive producer, plain
// confirmed at 502, 2856/2880 bytes; original products, grouping, iterators and calls remain.
// Round 430: Complete visibility result with original/complete close/complete very-close/both
// proximity producers: bool 560/636/512/628; byte 560/636/512/628. Complete close recovers frame 0x80
// but regresses; original body restored.
// Existing transform/relative/both complete setters 528/528/528; safe in-place transform
// 705 (frame 0x74), with relative/point/both 705/712/708; native transform initializer with
// relative and point producers 528. All vector producers restored; frame and saved homes remain.
// Round 240: complementary established/visibility/both/retention/established-retention/visibility-retention/
// all decisions 502/560/562/505/505/560/562; byte complementary direct decisions 562.
// Original independent searches, shared positive producer and all body values restored; frame 0x84/0x80 remains.
// Round 455: Late retention constant 558; with early scoring zeros 573; with late visibility constant 565;
// both 569; complete predicate role names on each graph 558/573/565/569. Late visibility recovers
// frame 0x80, but all regress. Original observations, calls, defaults and body restored.
// Round 38 (m3 lane 11, plain): forward copied or transformed straight from the unit 745 (2807 B);
// long second search counter 565; facing/score zeros at the unit block top 575; existing
// object_get_forward 713 (frame 0x74, forward block exact); with score zeroed at the iteration top and
// approach/facing at the unit block top 436 (frame 0x80); then strongest_node assigned before strongest
// 278; strongest_node declared before best_node 434, both 276; score before the threshold 270 (kept);
// with the long second counter 271, and player NULL before the first search 396; relative velocity
// through vector3d_from_points3d 262 (kept, relative block exact); visible or retain set first
// 500/497; C-style flag declarations in either order 262/262; NONE reset first in the positive branch 262.
// On the 262 body: best_level (and strongest) declared before the memset 259/259 (retail's immediate
// zero store and loop entry; a 3-point gain, not kept); with a shared iterator-start helper for the
// file's three prop walks 259 (the walks still match); with the long second counter 260; visibility
// as one expression or an if/else 450/450 (2841 B).
// Round 45 (lane 11; fast image 199 at 2880 bytes for this body, 0x25d810 builds differently there): the
// established/visible flags renamed so their names sort the other way 199/199/199 (identical code: the
// byte slots do not follow names here); the slot search with a long counter (retail's pointer-walking
// loop, as the first search) 199 fast, 263 plain (2848 bytes); the player cleared before the first search
// with it 375, alone 384 (the not-found exit then threads past the index test, which retail keeps). The
// existing ai_player_get/ai_player_index_get calls: ai_player_get stays out of line (its file is /Ob1;
// retail inlines it here) 867, with a forceinline declaration 877; ai_player_index_get for both searches
// (the second search is then CSE'd away) 822/797/818 for a long index with the player cleared first, a
// short index, and a short index with the player cleared first.
// Round 36 (lane 13; plain checks, and a one-file LTCG link of this file with its callee closure and the
// ballast, equal to the full build; --fast is wrong here, its reduced image builds 0x25d810 differently):
// the view through the existing 0x25d740 262 (same code); the walk through the existing 0x26be00/0x26be30
// 262 (same code); the player through the existing ai_player_get/ai_player_index_get 2616 B (ai.cpp is /Ob1:
// they stay calls, where retail inlines 0x1c8180 here); the slot search alone through ai_player_index_get
// 2659 B. Retail's search is ai_player_get's shape: player NULL first, a long copy of the short index for
// its NONE test, a long second counter; written so 408 (2850 B, the whole search then equals retail's, the
// rest shifts one instruction). `if (established || !(far && slow)) { if (established) {...} positive = score
// > 0; }` 262 (masked aligned 75 -> 60), with that search 407 (masked 51), with best_level/strongest
// declared before the memset too (immediate zero store as retail) 364 in the link harness; the same with
// `visible &&` kept in the outer test 281 (695/695 instructions); no `visible &&` in the old expression 269.
// Left: retail keeps direction i/j/k in xmm3/xmm2/xmm1 from the relative dot to the facing dot (ours folds
// each read; dot3f spellings and reordered terms compile the same), established/visible slot order (follows
// retail's extra established re-test on the hidden path) and the players loop's alignment jump.
// Round 33 (lane 14, plain; --fast builds this function differently, 2880 B and 199, with a callee caveat):
// the second player search with a long counter (retail's `cmp eax, 2` pointer loop) 263 (2848 B, aligned
// 116 -> 114); that plus the player pointer set to NULL before the first search 403; plus best_level and
// strongest declared before the memset 260 (aligned 112); plus the direction through vector3d_from_points3d
// 266; plus established/visible renamed 260 (same code: spill slots). The length gap is the scoring block:
// retail loads direction j/k before the relative test and i in both arms, keeps them for the facing dot,
// stores visible = false straight to its byte and threads the established test into the not-visible path.
// Round 30 (lane 2, plain): sequence-aligned counts (the check scores positionally) are 116 for this body.
// The search in ai_player_get's shape (player NULL first, long copy of the short index for its NONE test, long
// second counter) 408 (aligned 112); with best_level/strongest declared before the memset 405 (aligned 110:
// everything up to the players loop then equals retail; the only shift is the iterator's table pointer, loaded
// into ECX (6-byte load) where retail uses EAX (5 bytes) and reuses it for NONE, so our loop-top pad becomes
// jmp + lea ecx,[ecx] for retail's single lea ebx,[ebx] and every later instruction is one off). On that form
// the iterator's NONE fields chained 405, assigned before the table pointer 407 (the load stays in ECX), the
// iterator declared at the function's top 405. The same three iterator statements give retail's EAX form in
// the matched 0x138fa0 and 0x192b20, so the ECX choice comes from this loop's register colouring (ours uses
// ECX/EDX where retail uses EAX/ECX through the whole players loop).
// Round 74 (m3 lane 12; --fast listed with 0x25d810 equals plain): `score > 0` first in the positive expression 260;
// `if (established || ...) positive = score > 0.0f;` 258; `far_and_slow` named 251 (2880 bytes); positive
// assigned at the end of the established block with the rest as its else 194 (kept, plain; the difflib-aligned
// count rises 112 -> 142, the gain is positional); on that: the else as `else if (...) positive = ...` 257, with
// `far_and_slow` named 249, `else if (visible)` 194, score tested before the distance pair 195, the pair negated
// into `<=`/`>=` 257, best_level/strongest before the memset 191, a long second search counter 194, both 191.
// Compile-only (no LTCG) keeps direction i/j/k in xmm3/xmm2/xmm1 across the relative and facing dots as retail
// (visible in BL there); our LTCG build keeps visible in AL and folds every direction read. Calling 0x30bf0
// through a function pointer for the relative vector (diagnostic) did not change that (487).
// Round 348: native player/contact/both iterator aggregate initialization
// 394/194/394; with early constant results 391/191/391; both with native second
// search counter 402, plus early results 399. The 191 form gains only three and
// is restored; byte homes, direction preloads and entry operands remain.
// Round 295: all-axis normalized direction scalars before contact or velocity normalization,
// mutable/const and forward/reverse declaration orders, each 194. Original consumers restored.
// M297: Complete product terms named uniformly in all three scoring dots, six
// declaration orders kji/kij/jki/jik/ikj/ijk, then const kji/ijk [194, 194, 194, 194, 194, 194, 194, 194]. Original expressions restored.
// DH round 279: Player-visit native forward/point/direction scratch, seven declaration subsets then
// complete role names [194, 194, 194, 194, 194, 194, 194, 194]. Original executable body restored.
// Round 61 (lane 1, fast): second search with a long counter 194; player NULL first 399; with the index through a long local
// 404 (search equals retail; aligned 99); `if (distance < 15 && (visible || established))` with no visible test in the
// non-established arm 381 at retail's 2880 bytes (visible stays in memory and the test threads, aligned 97), the same
// without the search form 242; declarations before the memset 191 (a gain of 3, not kept), with the rest 378-239. Named
// direction scalars after the last normalize 381 (same code). Diagnostics, reverted: direction's address stored to a
// global 497; all three normalizes through a function pointer with the vectors' addresses stored 555; only the relative
// normalize so, address not stored/stored 509/529: i/j/k load into registers after that call only with both, so retail's
// callers treat the normalize as killing an escaped direction. /Ow on the file 194 (same code; one flag diagnostic).
// Round 520: conditional approach maximum/complete absolute producer/native established
// byte subsets, then all with native visibility: 194/371/371/194/194/371/371/371.
// Maximum selection is neutral; complete absolute production regresses. Body restored.
// AC481: consume the actual point-provider result through the existing difference
// helper or a thrice-used position pointer; original/copied relative input and
// pure pre-clear result defaults, masks 0..7: 521/521/449/446/518/518/446/443.
// Complete original body restored; entry operands, byte homes and direction residence remain.
// DH297: Late score/facing/approach zero lifetimes, subsets 1-7, then all with
// native byte positive: 745/715/749/365/688/704/749/749. Score/facing release shrinks
// the frame below 0x80; original early zeros, predicates, observations and whole body restored.
// Round 535: independent first/second/both real-table pointer walks, then native long
// first/second/both ordinal combinations: 387/369/433/389/372/433/456/456. Original scans and body
// restored; entry operand order, established/visible bytes and direction residence remain.
// Round 537: acceptance-result false lifetime at player/admitted/geometry/distance
// boundaries, bool 194/194/194/194; byte 194/194/194/194. Original complete body restored;
// established/visible homes and normalized direction residence remain.
// Round 54 (m3 lane 14, fast listed with 0x25d810 = plain 194): `if (established || (visible && !(far &&
// slow))) { if (established) {...} positive = score > 0; }` (retail's one shared score test) 249 (2880 B;
// ours tests established before visible, retail threads the visible test into both arms); the positive arm
// with the NONE-slot case first 200; strongest declared before best_level 194; one positive expression after
// the established block 262; facing dot as forward*direction 194. Original body restored.
// N340: Whole actor/vehicle admission regions, original/failure-first/success-first
// trees excluding the original pair: 194/194/194/194/194/194/194/194. All restored;
// lookup operands, established/visible homes and direction residence remain.
// P313: Existing shared dots at absolute/relative/facing consumers on the recovered-frame graph,
// seven subsets, then all with the point-difference helper: 194/194/194/194/194/194/194/246. NOT kept:
// no exact arithmetic-association result. Original body and shared helper definitions restored.
// Round 208 (m3 lane 3, fast with 0x25d810): strongest's zero after the prop-iterator start 194, best_level's 195,
// both 195; the iterator start from the first actor lookup 729 (2843 bytes); `(short)p` in the first search 194;
// the players iterator declared at the top 194.
// J251: On frame 0x80, real direction/velocity/all-dot array traversals 636/194/298;
// direction+velocity, direction+dots, velocity+dots and all 636/643/298/643;
// all with descending input axes 743. NOT kept: loops retain runtime traversal or
// worsen homes/length; copy alone canonicalizes. Original body restored at 194;
// first +0x5c, direction SIMD residence and established/visible byte homes remain.
// DH343: Existing native component-array identity throughout direction/velocity/relative/forward,
// direction+velocity/direction+relative/direction+forward/all: 194/194/194/194/194/194/194/194.
// Original body restored; entry operand order, Boolean homes and direction SIMD residence remain.
// N356: Signed-octet established/visible/retain storage, seven subsets and complete plain-char family:
// 194/194/194/194/194/194/194/194. NOT kept: unmatched storage/result-lifetime forms.
// Original executable source restored; Entry index operands, exchanged Boolean homes and direction SIMD residence remain.
// P331: Post-search player/unit, slot-conflict and unseated-unit admission results, masks
// 1/2/4/3/5/6/7 then complementary all: 194/790/194/194/194/790/194/194. NOT kept: no
// equality/gain; original body restored.
// DH351: Explicit distance/absolute/relative normalization outcomes, all seven
// subsets, then both speed-result locals: 194 each. NOT kept: no gain; original
// tests and full body restored; entry operands, Boolean homes and direction SIMD residence remain.
// DH353: Slot-owned established/sentinel-owned visibility/complete retention arms,
// subsets 1/2/4/3/5/6/7: 195/710/710/710/701/718/707; failure-first full graph 707.
// NOT kept: no gain; original decisions, frame, observations and query calls restored.
// DH356: Complete facing/distance/speed score-contribution producers, seven subsets,
// then all zero lifetimes at the score region: 687/283/261/744/736/281/738/731.
// NOT kept: one-use result forms regress; original full body restored; query remains exact.
// Round 65 (m3 lane 14, fast, masked in brackets; base 168 [61]): the two searches are retail's existing helpers (same bytes in 0x1c8180):
// `ai_player_get` + `ai_player_index_get`, as matched 0x1bbf40 writes them: 849 (2642 bytes, both calls, the forward getter drops out of
// line too); with `inline` on 0x1c8180's definition in src/ai.cpp 795 (2682; its callers all still match); plus a `__forceinline`
// declaration of object_get_forward here 383 [52] at 2880, every search line retail's. Not kept (score rises). On that: scoring block with
// a `rejected` flag (`if (visible) {...; if (!established && far && slow) rejected = true;} else if (!established) rejected = true; if
// (!rejected) {...}`) 305 [27] at 2886, retail's block order; score test in both established arms 378 [54]; flag in the else only 383 [52];
// second search alone as the helper 769 (2680). Left on 305: the iterator's table pointer in ECX for EAX, one byte longer, so the head's
// 6-byte pad becomes `jmp` + 3 bytes and later lines sit one off; direction held in XMM1-3 across the dots. Same code on it: iterator set
// through an inline helper 383, stores reordered or chained 385, vehicle definition named 383, eligibility bool, inline eligibility
// helper, inline type getter, type read at each test, loop nested in the test 305 each. Next: that one scratch step, then this recipe.
// F404: Complete normalized-direction value at distance/query/absolute-speed/relative-speed
// boundaries, mutable then const: 429/429/429/439/429/429/429/439. NOT kept: no exact value-ownership form.
// Original normalizers, vectors, predicates and complete body restored; iterator/byte homes and SIMD residence remain.
// MiniMax B (11-06) round 2: no new form, no lower score (168); the first difference is still the
// table load at +0x5c, ours [eax + ecx + 0x58] against retail [ecx + eax + 0x58], and that load
// is the inlined 0x26be00, whose source sits in a file this lane may not edit, so the register
// roles cannot be swapped from here; the frame is retail's 0x80 and the normalized direction is
// still folded instead of being kept in XMM1..XMM3; the body is unchanged.
// MiniMax B (11-06): no new form, no lower score (168); the first difference is still the
// table-pointer load at +0x5c, where ours addresses it as [eax+ecx+0x58] and retail as
// [ecx+eax+0x58], the frame is still 0x7c against retail's 0x80, the iterator's table pointer
// still loads into ECX where retail uses EAX (which makes our loop head one byte longer and
// puts every later line one off), and the normalized direction is still folded instead of
// being kept in XMM1..XMM3 across the three dots; the body is unchanged.
// T63: Existing iterator start/advance/state-query inline contracts, seven subsets
// then all with target inline metadata: eight 168; exact query stays matched.
// NOT kept: no equality or gain; original body and all declaration metadata restored.
// P365: Three direction scalars captured after the absolute dot and before relative normalization,
// six declaration orders plus two immutable orders: eight 168. NOT kept: no native SIMD
// producer equality or gain; complete original body and helpers restored.
// P367: Independent live approach/facing/acceptance scalar-home identities, seven
// subsets and complete threshold identity: eight 168s. NOT kept: no native SIMD
// or player-iterator home equality; complete original body and names restored.
// P370: Uniform k/j-pair, i-term and complete accumulation boundaries in all three dots,
// masks 1..7 and immutable complete parts: 168/174/168/168/168/168/168/168. NOT kept:
// no SIMD/iterator recovery or byte match; original expressions and complete body restored.
// P373: Actual facing-excess/closeness/retention-span arithmetic parts, seven subsets,
// complete immutable parts: eight 168s, 2880/2880 bytes, first +0x5c. NOT kept:
// no SIMD/iterator/policy equality; original complete body and helpers restored.
// P377: Actual unit-velocity/actor-position/view-strength field receivers, seven
// subsets then complete immutable pointers: 168/168/168/168/168/168/168/168. NOT kept: no native iterator/pool/SIMD
// equality; original complete body, field observations and helpers restored.
// P380: First-walk result as native node/typed datum, walk-only or bare entry lifetime, while-return or
// for-cursor advancement on the retained shared-iterator and early-zero graph.
// Scores 168/753/168/753/168/753/168/753. NOT kept: while forms tie 168/2880; for forms regress to
// 753/2923, versus native 2880; early index, iterator and SIMD homes stay different.
// Original complete body restored.
// Round 138 (m3 lane 7, fast with 0x25d810, every 0x26be00 and ai_player_get user listed): 0x26be00's
// file is open to machine 3 (its owner prints ours). Retail's inlined iterator start puts the reloaded
// table base first (`[ecx + eax + 0x58]`, as in 0x1e23c0) and 0x25d770 the offset first, both matched here,
// so the order follows the context: 0x26be00's sum written offset-first 168 (same code, its eight matched
// inliners unchanged); the memset straight after the actor lookup 186 (first +0x31); the other actor as
// `other = NULL; if (...) other = actor_get(...)` 382. Round 65's recipe re-measured: both searches through
// ai_player_get/ai_player_index_get + `inline` on 0x1c8180 + a __forceinline object_get_forward declaration
// 383 at 2880 (all 16 users of those helpers still match; every search line retail's, one line late behind
// the iterator's table pointer in ECX, a 1-byte longer load, so the loop-top pad is `jmp` + `lea ecx, [ecx]`
// for retail's `lea ebx, [ebx]`); the same with a __forceinline ai_player_get declaration here in place of
// the ai.cpp `inline` 643 (2839 B, the call stays). All restored.
// Round 145 (m3 lane 8, fast; masked aligned in brackets, base 168 [64]): the game time through the existing 0x146650
// getter 168 [64] (same code); the two constant tick conversions as calls of the existing 0x1469f0 699 at 2826 bytes
// (it stays out of line; its body is inline assembly and its own file declares it noinline, which of the two keeps it out was not isolated); the players iterator as an aggregate initialiser 380 [62] at 2883
// bytes (a zero store for the datum, table pointer still ECX); its table pointer stored last 170 [64]; the table pointer
// through a forceinline getter with a result local 168 [64] (same code); the table pointer read into a local ahead of
// the vehicle lookup 396 [69]. Retail's two searches are the bodies of 0x1c8180 and 0x1c8150 (long counter, the slot
// stored as a dword), as lane 14 r65's recipe has them; that recipe still waits on the iterator's register. After the
// last normalize retail loads direction.j and .k into XMM2/XMM1 ahead of the branch and reuses them for the relative
// and the facing dot; ours reads the direction from memory at each product.
// Round 82 (m3 lane 1, fast with 0x25d810 = plain 168): 0x26be00's lookup written as an indexed element of the table
// 168 (same code, 0x26be00 and its users unchanged); the scoring test as a `consider` flag set in the visible arm
// (`established || !(far && slow)`) and from `established` otherwise, with one score test under it 239 (2886 B); a short
// threshold 168 (same code); threshold declared before score 174; the unit index assigned inside the player test and
// the slot stored without its cast 168 (same code). Diagnostics on the direction residence, reverted: an inline copy
// of the normalize body defined in this file 168 (same code); `direction`'s address stored to a scratch global with
// the relative normalize called through a global function pointer 545 (2923 B): the three direction loads then sit
// ahead of the test and both dots multiply by registers, close to retail (retail sinks the i load into both arms);
// 0x30bf0's magnitude through a one-line inline helper 168 (same code, 0x30bf0 still matches); 0x30bf0 reading its
// parameter through its address 513 (0x30bf0 21, its convention changes). Retail's shape needs the normalize call to
// be able to write `direction`; no form of 0x30bf0 that keeps its bytes makes our link think so.
// M3 lane 10 r90 (fast with 0x25d810/0x26be00/0x25d740, all MATCH): no gain. The iterator's datum index stored before its index 170; visible
// as one direct bool (`reference == NONE || ... >= 1`) 428 (frame changes); the byte alias of the actor dropped 168 (same code). Re-measured:
// player NULL before the first search 373; the elapsed counter read at each use 168; the NONE fields chained 170. Every other natural form
// screened this round (prop/state getters, threshold and decrease arithmetic, the close flags) is already listed above.
// Round 86 (m3 lane 1, fast with 0x25d810; aligned/masked in brackets, base 168 [80/38]): the first scratch-rotation
// difference is the other actor's lookup (retail reuses EAX for the object pointer, ours takes ECX, and the actor lookup
// after it is one step on). LEAD: the object read into a pointer local and its actor index read at each use
// (`s_slot_object_view *object = object_get(node->object_index); ... object->actor_index == NONE ? NULL :
// actor_get(object->actor_index)`) 163 [75/38], that lookup then exactly retail's (a gain of 5, under the bar). On it:
// lane 14 r65's search recipe (ai_player_get/ai_player_index_get, `inline` on 0x1c8180, a __forceinline object_get_forward
// declaration) 378 [74/36], all helper users matched: the search lines are retail's, the registers on both sides of them
// one rotation step on, as at the iterator, so retail makes one scratch allocation more than ours before the iterator;
// on that, 0x1c8150 with an early return 367 (0x1c8150 and five callers then differ; reverted at once), the vehicle index
// read once into a local 204 [79/40] (ours keeps it in ESI where retail reloads it; the loop-head pad realigns, not a
// real gain), the vehicle object fetched again after the type test 378 (same code); on 163 the vehicle index local 425.
// Round 78 (m3 lane 14, fast unless marked; masked aligned in brackets, base 168 [59]): the other actor's object as a
// named pointer used for both reads (`other_object = object_get(node->object_index)`) 163 [59], plain 163 (aligned 80
// -> 75: that block's EAX/ECX/EDX homes become retail's; a gain of 5, not kept); the same lookup written out at both
// uses with no index local 168; the existing 0x1df560 called in place of team_is_enemy 679 (2797 bytes, stays a
// call); the player pointer as a ternary 372. On 163: score declared at the loop top 374 (2884 bytes); a long player
// slot 385 (2899, a re-measure of the listed long player slot); a short first-search counter 171; the vehicle read
// through object_get() at both uses 622 (2902); the player pointer declared at the loop top 368; the index named again
// beside the object pointer 168; re-measure of round 33's long second counter 164. Diagnostics, each in src for one
// --fast check and reverted at once: one or two volatile reads through the address of the player table global, or of
// an actor field, ahead of the players iterator move the first difference to +0x13, so they do not isolate the table
// pointer's register in this function.
// Round 67 (m3 lane 15, fast with 0x25d810): retail inlines 0x1df560 here (its 0xbfe60/0x15e020 calls), as the file's
// team_is_enemy copy already does; the copy as one single-exit block (diagnostic, header restored) 168 (identical code); the
// two player-datum unit reads through game_engine_events.h's inline event_player_get 168 (identical); the vehicle lookup
// written out in place of object_get 168 (identical: inline calls add no scratch step here); the second search's counter
// as long 169 (that loop then takes retail's stepped-pointer shape, `cmp eax, 2`, registers aside); with the player
// pointer also built from a long copy of the found index 375 (both searches retail's shape but for registers and where
// `xor edi, edi` sits; the table pointer still ECX). The table pointer's ECX is the players loop's colouring (ECX/EDX
// for retail's EAX/ECX throughout); `mov eax, [abs]` is one byte shorter, which moves the loop-top pad. The unknown23
// test through the `prop` local instead of a fresh prop_get 655 (2845 bytes: retail reads it afresh).
// Round 185 (m3 lane 4, fast with 0x25d810/0x26be00/0x26be30/0x25d740; fast base 168 = plain): the prop iterator
// started before the memset 690 (first +0x13); visible as one direct value (`reference == NONE ||
// prop_ref_get(reference)->unknown27 >= 1`) 428 (713 lines: the flag leaves its byte home); the node index read from the
// iterator at both uses with no index local 168 (same code); the prop index as `actor->prop_index` at its three uses
// 168 (same code); the best level stored as `actor->unknown328` 168 (same code). Re-measured on the 168 base: the
// unknown5e test through the `state` local (the cached state test, 707 earlier) 430; positive as
// `(established || !(distance > 3.5f && approach < 0.5f)) && score > 0.0f` (round 74's `score > 0` first, mirrored) 239.
// m3 lane 5 r169 (fast with 0x25d810; aligned/masked in brackets, base 168 [80/38]): the scoring block with the
// established part written in both arms (`if (visible) {...; if (established) {...} else if (...) ...} else if
// (established) {...}`, for retail's cross-jumped entry stub at 0x266f93) 392 at 3005 B [121/60]: the copies are not
// merged. Re-measured round 78's other-object pointer 163 [75/38]; on it: the iterator's NONE fields chained 165, the
// player pointer declared before the first search 368, `visible` initialised directly from the reference test 423,
// `(established || visible)` in the outer test 234 (2882 B), the prop record looked up inside the unknown23 arm 499
// (2859 B). Retail stores visible = true ahead of the 0x25d810 call
// and treats 0x30bf0 as killing an escaped direction (round 61's diagnostics); our compile-only build does so too,
// so that residence follows how the link sees 0x30bf0 (its file and flags), not this body.
// MiniMax S (11-10): no new form, no lower score (168); the players iterator's table pointer still loads into ECX where retail
// uses EAX, and the entry loop's index compare and the iterator's setup still differ.
// M3 lane 2 r73 (plain with the file's 32 functions, 0x25c9d0, 0x264b50 and 0x1e34e0; aligned 107, masked 64 at 168): the
// one-use state record read at its use 361 (first difference +0x35); the direction through vector3d_from_points3d alone 174
// (masked 64). Re-measured on this base (earlier at 500-560 and 194): very_close as one direct bool 619 (frame 0x7c; also
// with its declaration left in place, 619), close as one direct bool 620 (frame 0x7c), positive as one test after the
// scoring block (score stays 0 when the block is skipped) 265 (2898 B). Retail keeps both close flags as stack bytes.
// m3 lane 1 r92 (fast with 0x25d810/0x26be00/0x25d740, control 168; aligned 107, registers masked 67): the first difference
// is the inlined 0x26be00 lookup's address operands (`[eax + ecx + 0x58]` for retail's `[ecx + eax + 0x58]`), then the
// listed rotation steps (other object, other actor, players iterator), the first search's NULL player (retail `xor edi,
// edi` before the scan), the second scan's stepped pointer, the direction residence and the scoring block. New finding: in
// the positive arm retail keeps the decay arm's `[0x320] = ax; [0x31c] = slot` tail and the NONE-slot reset jumps back
// into it, where ours keeps the reset arm's copy and the decay arm jumps forward (same block order, other merge direction).
// A `short cooldown` local for the decay test and store 168 (same code); re-measured on this base: the reset chained as
// `actor->unknown31e = *(short *)(data + 0x320) = 0;` 168 (same code); diagnostic: the two reset stores in the other order
// 168 (same code). No other untried natural form found. Body unchanged.
// M3 lane 7 r156 (fast with the file, 0x25c9d0, 0x26d370, 0x263740, 0x25d810, 0x26be00, 0x25d740; base masked 64): `retain`
// assigned directly in the not-positive arm 211 (2882 B, masked 62); the positive arm's decay through a `short cooldown` local
// with an unconditional store (`if (cooldown > 0) cooldown -= 2;` then the store, retail's `jle` onto its store) 169 (both arms
// share the store tail, but ours keeps the reset arm's copy and emits `sub eax, 2` for retail's `add eax, -2`); the decay as a
// ternary store 173; that local form with the reset arm first 174; the established decrease test as `!(distance > 3.5f)`
// (retail's `ja` sense) 239. Body unchanged.
// m3 lane 14 r88 (fast with 0x25d810, 0x26be00, 0x25d740, all MATCH; 0x263210's fast DIFF 292 is a reduced-image artefact,
// it shows on the unchanged body too): 0x26be00's own lookup written as an array index (it stays matched) 168 (same code: the
// inlined table load's base/index order does not follow that spelling); the positive arm's slot store written in both arms
// 481 (2896 B); re-measured on this base, the NONE reset first 174 (the merge then goes retail's way, the reset arm jumping
// into the decay arm's 0x320/0x31c stores, but the reset arm is then laid out first). Body unchanged.
// MiniMax B (11-11): no new form, no lower score (168); the first difference is still the table load at +0x5c, ours
// [eax+ecx+0x58] against retail [ecx+eax+0x58], a base/index order the compiler picks; the frame is still 0x7c against
// retail's 0x80 and the normalized direction is still folded instead of being held in XMM1..XMM3 across the dots.
// T101: Complete conditional byte-counter additions for active/close/very-close,
// sets 1..7: 621/419/621/338/632/607/649; complete conditional publications 652.
// NOT kept: every form regresses; arithmetic/extra-store shapes do not match.
// Original complete body restored; iterator, player-loop and SIMD residence remain.
// P474: Standard k-seeded reverse-coordinate reductions at absolute, relative
// and facing dots, seven subsets then explicit operation contracts.
// Native iterator homes and normalized-direction SIMD residence remain.
// Scores 506/494/593/559/645/639/696/775. NOT kept: ties/regressions;
// original executable body and helper contracts restored.
// P481: Actual point/absolute/relative scratch final-consumer scope ends, seven
// subsets, then all with read-only unit receiver: eight 168s at 2880/2880.
// NOT kept: no native iterator/search/SIMD equality or gain; original scopes,
// producers, helpers and complete executable body restored.
// P484: One complete actor/vehicle eligibility result bool/byte/short/long,
// positive then rejection-owned: 434/434/434/434/434/434/434/434. NOT kept:
// shared failure/result storage misses equality and shortens extent to 2839/2880;
// original guards, resets, iterators, searches, geometry and entire body restored.
// MiniMax H (11-14): no new form, no lower score (168): the first difference is still the inlined 0x26be00 and the table load at +0x5c, whose helper is defined in another file.
// M3 lane 13 r91 (fast with 0x25d810, control 168; difflib-aligned counts with addresses masked in brackets, base [80]): no
// `positive` flag, the far-and-slow case written `else if (distance > 3.5f && approach < 0.5f) score = 0.0f;` under the
// established block and the arms chosen by `if (score > 0.0f)` 168 [80] (same code); the far-and-slow zeroing moved into the
// visible arm (`if (!established && distance > 3.5f && approach < 0.5f) score = 0.0f;`) with the outer test reduced to
// `distance < 15.0f` 243 [68] at 2890 B: the scoring block then takes retail's block order (visible arm first, the far-and-slow
// exit inline, the not-visible arm entering the established block) with no flag; the same keeping `(visible || established)`
// in the outer test 242 [79]; that 243 form with round 65's recipe (other-object pointer, ai_player_get/ai_player_index_get,
// `inline` on 0x1c8180, a __forceinline object_get_forward declaration; all 15 helper users matched) 300 [59] at 2886 B, 695
// instructions as retail: what is left there is the iterator's table pointer register, the direction residence across the
// two dots and the positive arm's merge direction. Re-measured: player NULL first 373 [92], long slot counter 169 [84], both
// 376 [87]. Diagnostics, reverted: n = 0..7 unused long locals at the top 168 each (the base/index order and the table
// register do not follow the symbol count); the recipe with the scoring block removed still loads the table pointer into
// ECX with NONE in EAX, so that choice is local to the iterator start. Body unchanged.
// m3 lane 8 r166 (fast with the file, 0x25c9d0, 0x26d370, 0x25d810, 0x26be00/0x26be30, 0x25d740 and the 15 users of 0x1c8150/
// 0x1c8180): re-measured round 65's recipe (ai_player_get/ai_player_index_get, `inline` on 0x1c8180, a __forceinline
// object_get_forward declaration) 383 and with round 86's other-object pointer 378 (both at 2880 B, every other listed
// function matched): on 378 every line up to the players iterator start is retail's but the inlined 0x26be00's `[eax + ecx +
// 0x58]` and the jump targets the one-byte shift moves; at the iterator start ours loads the table pointer into ECX and
// schedules `or eax, -1` and `lea esi` ahead of its store, retail loads it into EAX, stores it and then reuses EAX for NONE.
// Diagnostic (reverted at once): on 378 the relative normalize called through a global function pointer with direction's
// address stored 525 (2921 B): the iterator still takes ECX, so that register does not follow the direction residence.
// Also on 378 (same code, 378): the vehicle test as `!(vehicle_type == 0 || vehicle_type == 1 || vehicle_type == 4)`; the
// players iterator declared ahead of the vehicle lookup. Every free register choice up to the vehicle test's `xor ecx, ecx` is
// retail's; the first one after it (the iterator's table pointer) and those inside the players loop are one rotation step on.
// M3 lane 14 r95 (fast with the file's 33 matched functions and 0x26be00's users 0x1b99d0, 0x1c1d50, 0x1e23c0, 0x25b440,
// 0x25d770, 0x25d810, 0x267840, 0x267c50, all MATCH): 0x26be00 (ours now, inlined at the first difference) written as one
// statement without its one-use object pointer 168 (same code: `[eax + ecx + 0x58]` stays); the actor's `data` alias
// dropped for `((byte *)actor)` at its 30 uses 168 (same code); the other actor as `other = NULL; if (index != NONE) other =
// actor_get(index);` 382 (block layout moves); the prop flag through the `prop` local instead of the second prop_get 655
// (2845 B: retail fetches it again); the players threshold typed short without the two casts 168 (same code).
// P503: Actual actor/vehicle/unit provider references in seven sets, then readonly vehicle/unit providers:
// 168/168/168/168/168/168/168/168. NOT kept: All eight tie 168 at 2880 bytes; iterator base/index encoding, player
// table register, direction SIMD retention and scoring merge are unchanged. Reference-only allocation forms lack
// byte equality. Original complete executable body restored.
// M3 lane 2 r86 (fast with 0x25d810; 0x26be00's eight users MATCH throughout): 0x26be00's lookup spelled index-first
// (`(index & 0xffff) * size + data`) 168 (same code: the inlined `[eax + ecx + 0x58]` stays); the players iterator's datum
// index in a named local for both searches 168 (same code); the positive arm as `if (slot == NONE) reset; else if (slot
// != player_slot) continue; else if (cooldown > 0) decay;` 174, with the middle test positive and `else continue;` 174;
// the first search's index widened into a long local for the NONE test and the address 372 (that block becomes
// retail's `movsx eax, si; cmp eax, -1`, but the players loop's registers rotate). Re-measured: 0x1c8150 for the slot
// search alone, and for both searches, 769 each (2680 B, a call); 1 to 7 unused locals 168 each.
// MiniMax R (11-16): no new form, no lower score (168); retail keeps the direction's three components in XMM1/XMM2/XMM3 across the relative and facing dot products where this build reads them from the frame again, and the two player searches still differ (retail's first search compares the index in 32 bits with the table base in EDX and the result in ESI, ours in 16 bits with the base in ESI and the result in EDX, and retail's second search steps a pointer where ours scales the index).
// MiniMax H (11-12): no new form, no lower score (168): the first difference is still the inlined 0x26be00
// lookup's address operand (ours [eax+ecx+0x58], retail [ecx+eax+0x58]), a base/index order the compiler
// picks when the helper is expanded, and that helper's body is in src/unknown_26bda0.cpp, which is not mine;
// the permuter refuses this function because the reduced image and the full image disagree.
// MiniMax B (11-11): no new form, no lower score (168); the first difference is still the table load at +0x5c, ours
// [eax+ecx+0x58] against retail [ecx+eax+0x58], a base/index order the compiler picks; the frame is still 0x7c against
// retail's 0x80 and the normalized direction is still folded instead of being held in XMM1..XMM3 across the dots.
// MiniMax I (11-15): no new form, no lower score (168): retail's second player search keeps a dword result at +0x1c and a
// 32-bit counter with a stepped pointer, and the result is read back as a word, so typing that result long with a long counter
// measures 365 (2893 bytes against 2880) and is not kept; the first search has retail's shape already (a 16-bit result in SI, a
// 32-bit counter) and differs only in the register that holds the table base (EDI here, EDX in retail); in the positive arm
// retail zeroes +0x31e and jumps back to the one store of the +0x320 count, while this build stores both in the else branch and
// falls through to the +0x31c store.
// M3 lane 14 r100 (fast with 0x25d810, 0x26be00, 0x25d740, all MATCH; base 168): the iterator start written as the file's
// sibling idiom `iterator.next = actor_get(actor_index)->first_prop_index;` 168 (same code: the reloaded table's
// `[eax + ecx + 0x58]` stays; retail's own 0x26be00 body has that order too, `[eax + edx + 0x58]`); the same as an array
// index on the table (diagnostic) 168 (same code); the start through the `actor` local 559 (retail reloads the table); the
// relative and facing dots through dot3f (`dot3f(&relative, &direction)`, `dot3f(&direction, &forward)`) 168 (same code:
// the direction stays in memory); `direction` declared at the players-loop top 168 (same code).
// M3 lane 1 r112 (fast with 0x25d810 listed, equal to plain): the slot search with a long counter 169 (2880 B: the loop
// is then retail's exactly, masked 35 -> 32; plain 169 too); with `player = NULL` declared ahead of the first search
// 376 (the not-found exit threads past the index test); with a long copy of the short index for its NONE test and
// subscript (`long table_index = player_table_index;`) 375 (masked 30: the search is retail's but for where `xor edi,
// edi` sits); with the player as one ternary 184; the facing dot's products written forward-first 168 (same code).
// b8E (11-17) walk against retail, fast build on r836 (168, 2880 B, as before): no logic, offset, field, callee or
// constant error found. Walked: the prop walk 0x2666b0-0x2668c8 (`!prop` skips the strongest test at 0x266743, a failed
// unknown5e test does not, 0x266755; 0x2672e0 returns its view in EAX, 0x26679f `mov edi, eax` feeds 0x267700, ours
// passes `view`); the flags 0x2667c7-0x266899; the tail 0x2668cd-0x26690a; the 0xa8/0xa9 events 0x26690f-0x266a5b; the
// gates 0x266a5b-0x266b5d; the players loop 0x266b70-0x267147 (every constant read; every jcc sense equals ours, NaN
// included, except one). That one: the decrease test `else if (distance <= 3.5f)` compiles `comiss 3.5, d; jb` (NaN
// skips) where retail 0x266fcc is `comiss d, 3.5; ja` (NaN enters); NaN cannot reach it (0x266db3 `jbe 0x26713c` drops
// it), so no behaviour differs. `!(distance > 3.5f)` there gives retail's sense and measures 239 (fast, r836), 701
// instructions against 695: not kept. Facing lives only in xmm1 (0x266f39); the stack zero at 0x266c51 is what the
// not-visible arms reload (0x266f9f, 0x26705f), as ours `facing = 0.0f`. The far-and-slow exit 0x266f8e skips the score
// test; ours reads `score > 0` on the same paths. Body unchanged.
// M3 lane 2 r95 (fast with 0x25d810/0x26be00/0x25d740, all MATCH; control 168): retail's positive arm keeps the decay arm's
// `[0x320] = ax; [0x31c] = slot` tail and the reset arm (laid out after the join) jumps back into it, so its unmerged
// layout had the reset arm first. The reset arm written first (`if (slot == NONE) reset; else { mismatch continue;
// decay; }`) 174 (2880 B: the merge direction is then retail's, reset jumping to the decay's 0x320 store, but the reset
// block stays ahead of the decay where retail places it after the join); with the slot search's counter long as well 175;
// the slot store written in both arms 481 (2896 B, first difference +0x35, the duplicate store kept), the same with the
// reset arm first 481; the approach maximum as `approach = value > approach ? value : approach;` 168 (same code).
// M3 lane 3 r256 (fast with 0x25d810, 0x26be00, 0x25d740, all MATCH; control 168): the players iterator started through a
// file-local inline setter of its three fields (data, then NONE index and datum index) 168 (same code: the table pointer
// still takes ECX); the first normalize through the header's inline normalize3d 405 (2954 B), the relative one 507 (2967 B);
// approach and facing in two declarations 168 (same code); the player pointer as `if (index == NONE) player = NULL; else
// player = &...;` 374.
// Round 620: the inlined iterator load still exchanges base and index. Typed proximity fields 168;
// typed winning level and view influence 168; one view influence read 409; typed proximity with retained
// other object 163 (NOT kept: five-point gain above 30), plus one view influence read 404;
// absent view rejected first 589; direct proximity predicates 621, with retained other object 616.
// Named primary/other/both reference handles 168/168/168, proximity assigned from both 587.
// Observed object and both handles 163. NOT kept: the five-point gain at 163 is below the eight-point cutoff.
// Actor lookup delayed 595, both lookups delayed 592, shared separation 379. Iterator SIB, player searches
// and direction residence still differ.
// MiniMax S (11-17): fast build on r852: the permuter's 2 tries and the source order of the inlined 0x26be00 both stay at 168;
// the prologue and the frame (0x80 in both) match instruction for instruction and the first difference is the inlined 0x26be00
// reading [eax+ecx+0x58] where retail reads [ecx+eax+0x58] (the same address, the two registers swapped), and the player loop
// further down allocates the table base and the index to different registers.
// M3 lane 7 r177 (fast with 0x25d810/0x26be00/0x25d740/0x26be30/0x2662f0/0x266540, all MATCH; control 168, aligned
// 107): the slot search's counter long 169; 0x26be00 in the array-index form 168 (same code); the score through a
// reference-bound local 168 (same code); the decay read into a named short before its store 168 (same code); the
// relative vector ahead of the velocity copy 266 (695 instructions, aligned 122).
// DH398: Normalized direction snapshot after its call, distance guard, contact lookup,
// or relative construction, as a vector or three scalars 429/429/429/429, 168/168/168/168.
// NOT kept: Vector copies enlarge the frame to 0x8c. The scalar snapshots reproduce the baseline, including the iterator SIB and the direction reloads. The original direction consumers are restored.
// The first difference reverses the base and index in the inlined iterator load. Both builds have a 0x80
// frame. The player scans retain different registers even when they share the table and datum index in
// source. shared datum index for both searches 168; shared player table for both searches 168; shared
// player table and datum index 168; first scan selects player pointer 378; player selected from first
// scan bound 375; slot selected from second scan bound 370; both searches select from scan bound 189;
// player pointer selected after first scan 374. NOT kept: the retention threshold was not met.
// M3 lane 3 r261 (fast with 0x25d810, 0x26be00, 0x25d740, 0x26be30, 0x2662f0, 0x266540, 0x267700 and 0x2672e0, all
// MATCH; control 168): the other actor's lookup as `s_slot_object_view *object = object_get(...); other =
// object->actor_index == NONE ? NULL : actor_get(object->actor_index);` 163 (the type-2 arm is then retail's line for
// line: the object pointer reuses EAX and the actor table takes ECX, as round 620's retained other object found; a
// five-point gain, under the bar); that lookup as an if/else on `other_index` 168; as `other_index != NONE ?
// actor_get(other_index) : NULL` 173; on the 163 form: the slot search's counter long 164, with the player as a ternary
// on the found index 179, the direction built by vector3d_from_points3d 169. Left on 163: the first iterator load's
// base/index order, the players loop (retail's table pointer in EDX, the datum index in EBP, the found index in ESI, the
// player in EDI, and no jump over the loop-top padding), and the direction's components held in XMM1..XMM3 across the
// relative and facing dots (retail loads two of them ahead of the relative-length test).
// M3 lane 11 r121 (fast with 0x25d810, MATCH each time; control 168): the players iterator started through a file-local
// inline helper returning the iterator by value 383 (2883 B: the whole iterator is copied, the table pointer still misses EAX;
// diagnostic for a scheduler boundary, not kept); the two NONE stores chained 170; the players iterator declared at function
// scope 168 (same code); the actor looked up as the byte pointer first with the typed actor derived from it 168 (same code: the
// iterator start keeps `[eax + ecx + 0x58]`); the byte alias dropped, the raw offsets through `(byte *)actor` 168 (same code).
// Shared actor displacement with pool pointer, pool reference, refreshed data or field reads:
// 167 each, first +0x1a7. Typed indexing across the same reads: 168 each.
// NOT kept: the one-point SIB gain is below the retention threshold.
// M3 lane 5 r200 (fast with the eight callees, all MATCH; control 168; on lane 3 r261's 163 form unless noted): `visible` as
// `reference == NONE || prop_ref_get(reference)->unknown27 >= 1` 423 (the frame changes); the iterator's NONE fields chained
// 165; the player as a ternary on the found index 367; both searches in ai_player_get's shape (player NULL first, a long copy
// of the short index for its NONE test, a long second counter) 378 (register-masked aligned 41 -> 39: both searches are then
// retail's line for line, one line late because the iterator's table load takes ECX where retail's takes EAX); on that, the
// NONE fields first 380, the iterator set up before the vehicle lookup 401 (2889 B), the NONE fields chained 380.
// M3 lane 8 r194 (fast with the nine callees, all MATCH; control 168): the players iterator's NONE fields in one chained
// assignment 170; the established decay as `score += 1.0f - MAX(distance - 2.5f, 0.0f);` 168 (same code); the positive arm's
// decay through a `short &` binding to the 0x320 field 168 (same code: the reset arm still holds the shared 0x320 store); the
// zero-distance `continue` ahead of the established and retain flags 182; the established flag computed after the visibility
// lookup 618. Body unchanged.
// M3 lane 6 r200 (fast; control 168): re-measured round 65's search recipe (both searches as the existing 0x1c8180 and
// 0x1c8150 helpers 849 at 2642 B; `inline` on 0x1c8180's definition 795 at 2682 B, all its callers still matched, the
// forward getter then drops out of line; plus a `__forceinline` declaration of that getter 383 at 2880 B with every search
// line retail's); a dead field read beside the vehicle lookup on it 383 (eliminated). On the base: the other actor as `other =
// NULL; if (other_index != NONE) other = actor_get(...)` 382; very_close declared ahead of close 406; `facing, approach`
// declared in that order 170; `close` as one direct `||` expression 620 (first difference +0x0); the other-actor ternary
// with the test negated and the arms swapped 173. Still left on the recipe: the players iterator's table pointer in ECX for
// retail's EAX (`mov eax, [abs]` is a byte shorter), which shifts the loop pad and everything after it.
// M3 lane 7 r186 (fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, all MATCH; control 168, aligned/masked
// 107/88): `player` cleared before the first search and the slot search on a long counter 376 (702 rows; the slot search
// becomes retail's pointer walk, the NONE test threads); the player through the existing ai_player_get with the long slot
// search 849 (2642 B: ai.cpp's /Ob1 keeps it a call, re-measured); ai_player_get's shape written out (player NULL first,
// short index copied to a long for its NONE test, long slot counter) 383 (107/83: both searches are retail's instruction for
// instruction, but the players table then loads into ECX, a 6-byte load against retail's 5-byte EAX load, so the loop-top
// pad becomes `jmp` plus `lea ecx, [ecx]` and every later row is one off); plus the decrease test as `!(distance > 3.5f)`
// 317 (108/84); plus the established arm nested in `if (established || !(far && slow)) { ...; positive = score > 0; }`
// 377 (2882 B, 99/75: retail's block order for the far-and-slow test). Left: the players table's register at the iterator
// setup (the matched siblings' identical three statements load it into EAX) and the direction components, which retail
// keeps in XMM1-3 from the relative dot to the facing dot.
// M3 lane 5 r210 (fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and four neighbours; control 168, register-masked 41):
// the actor lookup written out (diagnostic for the iterator head's operand order) 168 (same code); the contact iterator
// declared first 168 (same code); best level and strongest declared after the iterator start 172; the players
// iterator's index and datum index stored before its table 170; the players iterator declared at function scope 168
// (same code).
// Contact step results declared in the while condition or advanced in the for loop score 168/168
// and 753/753 as a node view and prop datum, respectively. Keeping the other object across both
// actor-index reads scores 163/163 and 753/753. NOT kept: five-point gain at 163.
// Post-increment loss/age/both 168/168/168; separate increment publication
// loss/age/both 224/206/223; post-increment loss or age with shared actor displacement
// and other-object field reads 162/162 at 2880 bytes. NOT kept: the six-point gain
// leaves a score above 30. Player iterator and scoring registers still differ.
// M3 lane 16 r152 (fast with 0x25d810, MATCH each time; control 168; body unchanged): the vehicle-type test through a
// file-local inline predicate taking the type by value 769 (2687 B: one more inline function here moves the link's
// inline choices for the whole body); this file's own inline definition of 0x30bf0 (same name and body, in place of
// the declaration) 168 (same code, 0x30bf0 still matches: the direction's residence does not follow where the call
// binds); `direction` as an aggregate initializer 168 (same code); direction k and j named inside the relative arm
// 168 (same code: the copies fold back into memory operands). Re-measured: the two NONE stores ahead of the table
// store 170. Diagnostics (behaviour changes, reverted at once): the vehicle-type exit without its two reset stores
// 398, and the players iterator started with no NONE stores at all 385: in both the iterator's table pointer still
// loads into ECX, so that register follows neither the zero register of the reset stores nor the NONE constant.
// Reading of retail's relative arm: direction j and k load ahead of the relative-length branch and i in both arms
// (the skip arm at 0x266ed0, the join at 0x266ed6), all three then feeding the facing dot from registers, where the
// first dot (after the velocity normalize) reads them from memory in both builds.
// Other actor-index field reference or pointer 384/384, contact object handle 168,
// shared threshold distance 379, nested very-close tests 350, explicit qualified outcomes 168,
// complete view-state selection 619, named shared-target object handles 168.
// NOT kept: the field alias inserts an address addition. The explicit outcomes and handles tie.
// The contact head SIB and player iterator registers still differ.
// M3 lane 2 r119 (fast, plain agrees; 0x26be00/0x26be30/0x25d690/0x25d740/0x25d810 MATCH each run; control 168; aligned = rows
// outside a minimal diff against retail, addresses, stack offsets and registers masked, control 66). Kept, 158 at 2880 B
// (aligned 50), four parts that each need the others (leave one out: 235/163/224/163): (1) the outer test reduced to
// `distance < 15.0f` with `visible || established` tested after the facing block (the visible arm is then laid out first,
// as retail); (2) the decrease test as `!(distance > 3.5f)` (retail's `comiss d, 3.5; ja` sense, the b8E walk's one
// differing jcc); (3) the slot search on a long counter (retail's 32-bit pointer walk); (4) the other actor through the
// object pointer (`object->actor_index == NONE ? NULL : actor_get(object->actor_index)`, lane 3 r261's type-2 form).
// Steps: (1) alone 241 (2887 B, aligned 54); (1)+(2) 168 (2883 B, 695 instructions as retail, aligned 52); (1)+(2)+(3) 163.
// On (1): the established arm setting positive with the far-and-slow test as its else 247 (2890 B); the not-established arm
// first with positive in each arm 248 (2895 B, aligned 41). On the 163 form: player NULL first with a long copy of the short
// index for its NONE test 377 (the players loop then takes retail's registers, one row late behind the ECX table load), the
// long copy alone 369, NULL first alone 370. On 158: the far-and-slow test joined to the outer test ahead of the established
// arm, `if ((visible || established) && (established || !(far && slow))) { if (established) {...} positive = ...; }` 224
// (2880 B, aligned 34: the scoring block's layout is then retail's, the direction residence and the iterator remain; a
// nested test repeating its enclosing one, match-only); the iterator's NONE fields chained 160; the NONE reset arm first
// 164; the decay through a short local with one unconditional store 159; the players iterator's two NONE fields stored
// ahead of its table pointer 160. Diagnostic: 1 to 7 unused long locals at the top
// 168 each (the +0x5c base/index order does not follow the symbol count).
// Early player iterator index/datum/both before the vehicle lookup 398/398/410,
// before actor admission 423/423/421, with shared actor displacement and both
// defaults before the vehicle lookup or actor admission 409/420. NOT kept: the
// shared displacement fixes the head address encoding, but the other forms
// leave the pool register and player search differences and raise the score.
// M3 lane 2 r123 (fast with 0x25d810/0x26be00/0x26be30/0x25d690/0x25d740, all MATCH; control 158, difflib-aligned 96,
// register-masked 50; check.py --fast agrees on the lead). LEAD (match-only: an if/else order picked by score): the
// positive arm's skip test hoisted ahead of its dispatch with the reset arm first (`if (31c != NONE && 31c != slot)
// continue; if (31c == NONE) { reset } else if (cooldown > 0) decay; 31c = slot;`) 149 (2880 B, aligned 90, masked 44):
// the arm is then retail's row for row (the NONE test threads into the skip test, the reset arm sits after the join and
// jumps back to the decay's 0x320 store); the same with the decay arm first 158 (same code), so the gain is the arm order
// alone. Also: the slot store at the end of both positive arms 239 (2896 B: the then-arm's store reuses the slot loaded
// for its compare, CX, so the two copies differ and do not merge); the hoisted skip test with three plain statements
// (reset, decay, slot) 224 (2884 B). Re-measured on 158: the reset-first else-if chain 164; the reset arm first 164;
// player NULL first with a long copy of the short index 372 (the search lines are retail's, everything after them one row
// and one scratch step late behind the iterator's ECX load). Scoring block with no `visible || established` wrapper: the
// established arm setting positive with `else if (visible && !(far && slow))` for the rest 186 (2853 B; with the lead
// 177); the established block followed by one `established || (visible && !(far && slow))` test 255 (2848 B; with the
// lead 255). Diagnostic: one or two unused locals read from actor fields beside the iterator 158 (dropped before
// allocation; the iterator's ECX does not move).
// M3 lane 3 r283 (fast, control 158; body unchanged): the scoring block as `if (established) { ...; positive = score > 0; }
// else if (visible && !(far && slow)) positive = score > 0;` with no outer `visible || established` test 186 (2853 B); the
// vehicle-type test as `!(type == 0 || type == 1 || type == 4)` 158 (same code); the vehicle definition named and its type
// read at each of the three compares 363; `retain` assigned directly in the decay arm (`retain = !(count > limit || age <
// threshold);`) 201 (2882 B); the established block's approach bonus tested ahead of the distance bonuses 232. Reading:
// every instruction ahead of the players loop is retail's, yet the loop's table pointer is one scratch-rotation step off
// (ECX for retail's EAX); lane 2 r119's 377 form already gives the loop retail's registers behind that one-byte-longer load.
// Prop-view head 158, with the sibling cursor 158; iterator seeded before the clear 690, typed head before the clear 690.
// Winning handles read at publication 158; level stored after its handle 420; cached signed alert slot 499; unsigned slot check 526.
// NOT kept: the typed iterator forms tie and the remaining forms regress. The player iterator and direction homes still differ.
// MiniMax H (11-20): no new form, no lower score (158): the relative dot still reads the direction's components from
// memory where retail keeps them in registers (it loads the direction's j and k before the branch), the players
// iterator still takes the table pointer in eax where retail takes it in ecx, and neither the operand order in the
// three dots nor copying the direction's components into scalars changes anything; a permuter run found no variant.
// state and view gate 158, view and state gate 585, one state-first eligibility test 158, one view-first
// eligibility test 585, view-owned updates with nested state 585, view-owned updates with combined state
// 585, nested state and one view influence read 605, combined state and one view influence read 605.
// NOT kept: The state-first forms tie. The other forms shorten the body and raise the score. The one-read forms also disagree with retail’s two influence loads.
// The 0x80 frame agrees. The contact-head address reverses base and index, and the player iterator and direction registers still differ.
// Player-pointer and slot searches with bounded header tests, independently and together 363/353/179.
// Bounded slot with failure default 164, bounded pointer initialized by selection 362, shared table
// across separate scans 158, shared table with bounded scans 179, block-scoped bounded cursors 364.
// NOT kept: the shared table ties and the other forms regress at retail length. Contact-head address
// encoding and the player iterator's table register still differ.
// Shared admission and reset with positive/complement/presence-first/explicit-default actor tests,
// each with supported-type assignment or unsupported-type clear 401/401, 401/401, 459/459, 401/401.
// The contact-head address remains the first difference and the shared reset shortens the body.
// M3 lane 14 r140 (h2m fast with 0x26be00/0x25d810/0x25d740, all MATCH; control 158): the not-established far-and-slow
// decision inside the visible arm (`if (!established && !(far && slow)) positive = score > 0.0f;`) with the established
// arm after it setting positive itself, no `visible || established` block, 160 (2885 B: the scoring block then has
// retail's order, the established test jumping out to the bonus arm and the unseen path testing established before it, but
// the two score tests stay separate where retail shares one, and the zero/approach XMM roles and two slot pairs swap);
// that form with the far-and-slow test written first 233, with the visible decision as one direct boolean expression 227;
// one `established || (visible && !(far && slow))` block holding the bonuses and the score test 247 (2856 B); the
// established arm with `else if (!visible || (far && slow)) score = 0.0f;` and one score test 255 (2848 B).
// M3 lane 16 r174 (h2m fast with 0x25d810, 0x26be00, 0x26be30, 0x25d740, 0x25d690, all MATCH; control 158, aligned 93):
// the relative maximum as `approach = value > approach ? value : approach;` 158; approach and facing declared apart 158;
// the velocity dot through dot3f 158 (all same code); `facing` declared just ahead of the distance test (zeroed there)
// 706 (2854 B); the relative vector written out from the two velocities (diagnostic) 172 (2883 B). Retail loads the
// normalized direction's k and j into XMM1/XMM2 after the relative normalize and before its length test, and i into XMM3
// on both edges, then reads all three from registers in the facing dot. Body unchanged.
// M3 lane 4 r253 (h2m fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158): the stacked
// first lines merged into one note. Diagnostics for the head's `[eax + ecx + 0x58]`: 8, 16, 24 and 40 initialised dead long
// locals at the top 158/158/164/158 (the order never flips, so it does not follow the symbol count); the count block cleared by
// four long stores in place of the memset 688 (still `[eax + ecx]`). Forms: the head read as `actor_get(actor_index)`'s +0x58
// field with no 0x26be00 call 158, as `g_4f55f0->data + (actor_index & 0xffff) * 0x888 + 0x58` 158, product first 158 (all the
// same code: matched 0x1e23c0 forms the same CSE'd product and gets retail's data-first order, so the order is this body's
// context, not a spelling); strongest/best declared ahead of the actor 170; all three dots through dot3f 158, the relative and
// facing dots alone 158 (same code: the sum order is canonical and the direction still reads from memory). Body unchanged.
// M3 lane 16 r184 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158, aligned 96,
// masked 50). Reading of the head's `[eax + ecx + 0x58]` (tracer rank view): the add is ordered by rank, highest first;
// the product is the common subexpression shared with the actor lookup, and a compiler temporary ranks by its symbol
// number (here 0x702, rank 0x1e040), above the reloaded table field (0x18008), so the product becomes the base. Retail's
// data-first order needs that temporary's number, modulo 0x800, at or below 0x400: about 254 to 1278 more symbols ahead
// of it than this body creates. Diagnostic (reverted): 256 and 300 unused initialised longs at the top flip the head to
// retail's order, 157, first difference +0x428. The calls are already retail's, so retail's extra symbols would come
// from helpers expanded inline where this body writes their code out (the two player searches are 0x1c8150/0x1c8180's
// bodies, which stay calls from here). Tried: the distance test ahead of the established and retain flags 172; retain
// declared after the distance test 163; the relative maximum as a ternary 158; the reference test as `!(... >= 1)` 158
// (same code each); the players iterator's NONE fields stored before its table 160, datum index first 160, chained 160.
// Body unchanged.
// Typed alert recipient, typed iterated unit, both, named player record
// pointer/reference, one guarded unit-index read, two nested guards and
// one guarded read with typed alerts all 158. The contact-head address
// and player table register still differ.
// M3 lane 16 r186 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158, aligned 96).
// Reading of the direction registers (reassociation ranks, own words): each product's operands sort by rank, highest
// first, and a local's field ranks by when the source first names that field. Here direction's fields are named first
// (its three stores), then velocity's, relative's and last forward's (in the facing dot), so forward outranks direction
// and becomes the register operand of the facing dot; direction is then a foldable memory operand at both later dots and
// is never worth a register. Retail has direction as the register operand of the facing dot (`mulss xmm1, [esp + 0x48]`),
// so its forward fields rank below direction's: they were named before direction's stores.
// Diagnostic, reverted (an unused local only steers): `real probe = forward.k + forward.j + forward.i;` right after the
// forward lookup emits no code and makes the whole dot block retail's (direction's j and k loaded before the relative
// length test, i on both edges, the facing dot in place in XMM1-XMM3): 180 positional, aligned 53 (what is left: the
// head's address order, the two player searches, the far-and-slow block order and the count stores' order).
// Forms tried for a natural early naming of forward's fields: direction through vector3d_from_points3d with all three
// dots through dot3f 196 (aligned 71: direction does sit in XMM1-XMM3, but each dot then sums i, k, j where retail sums
// k, j, i; the helper's own term order, all six, gives the same code); that with the dot arguments swapped 196; direction
// through the points helper alone 164 (aligned 103); with the facing dot through dot3f 164; the points helper, dot3f at
// the velocity and relative dots and the facing dot direct with forward first 200 (aligned 74), direction first 164
// (aligned 105); the facing dot computed right after the direction's normalize 350 (2863 B), just ahead of the distance
// test 711 (2847 B). Symbol numbering is per function: 300 unused externs ahead of the function 158, a 300-local
// function ahead of it 158 (same code, the head stays `[eax + ecx + 0x58]`). Body unchanged.
// M3 lane 1 r167 (h2m fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, all MATCH; control 158, aligned 71,
// registers masked 29). Retail tests `established` with a `jne` to the bonus block and lays the far-and-slow test out
// as the fall-through, both reaching one shared `score > 0` test. Forms: inside the outer test `if (!established) { if
// (!(far && slow)) positive = score > 0; } else { bonus; positive = score > 0; }` 153 at 2885 B (masked 19: retail's
// block order, but the far path keeps its own copy of the `score > 0` test, the 5 extra bytes; the gain is partly that
// copy realigning rows behind the dot block, which is two rows short); the same with no outer test (`visible &&` in the
// far condition) 167 (2864 B); the far case zeroing the score with one `positive = score > 0` after the if/else 224
// (2880 B, masked 20); the first form with the reset arm first (`if (slot == NONE) {...} else {...}`) 159; `if
// (established) {bonus; positive = ...} else if (!(far && slow)) positive = ...` 219 (2880 B). Re-measured the note's
// joined form, `if ((visible || established) && (established || !(far && slow)))`, 224 (masked 20). Body unchanged.
// M3 lane 3 r315 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, all MATCH; control 158): the node loop's
// `if (!view) continue;` folded into the state test (`node->state >= 1 && view`) 158, with the 0x25d690 test joined as
// well 158; the iterator's index read at both uses (no `index` local) 158 (same code each); the second 0x25d690 call
// replaced by the `state` local 425 (retail calls it twice); the players loop's unit index read ahead of the player test
// 162. The two player searches stay this body's code because their own definitions (0x1c8150, 0x1c8180) sit in an /Ob1
// file whose seven other retail callers keep them as calls. Body unchanged.
// M3 lane 14 r163 (H2M_FAST with 0x26be00/0x26be30/0x25d690/0x25d740, all MATCH; control 158). Reading: retail's player
// lookup is 0x1c8180 expanded (pointer zeroed at the loop head beside the table load, the index a short widened for a
// long compare, `movsx eax, si; cmp eax, -1`); this file's written-out search compares the short and zeroes the pointer
// after it, and the getter stays a call (its file is /Ob1): BLOCKED-BY 0x1c8180's file flags. Forms: the player pointer
// started NULL at the loop top 365; that plus the found slot in a long local 372; the relative difference ahead of the
// velocity copy 253; the distance test right after the direction normalize 172; the reference query after the two
// vectors 283 (2898 B). Body unchanged.
// P674: Gate the unit handle on the player result, by conditional value or guarded assignment
// 158/158. Gate the datum pointer instead, testing its unit directly or selecting the handle
// 363/363. With the existing player getter the four forms score 838/838/833/833 and reserve
// 0x84 instead of 0x80. The two scans, contact-head addressing and later direction reloads remain.
// M3 lane 4 r282 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158; body unchanged).
// Reading of the players iterator's table register (allocator views, own words): `players.data = g_4e8c24` is a
// memory-to-memory move, and the register it goes through is picked after colouring as the first one nothing in its block
// still holds. The function-wide NONE constant is split into per-block pieces; its piece for the setup block holds EAX over
// the whole block, so the move takes ECX. Retail's move takes EAX and loads NONE into EAX after it, so there the constant
// did not hold EAX at the table store. The matched siblings with the same three statements (0x1bbf40, 0x1c9f30, 0x26ba60,
// 0x14cdd0) all move the table through ECX in retail with NONE in a callee-saved register, so 0x266640 is the odd one out.
// Forms: the iterator as a local type derived from the datum iterator with a constructor taking the table 158; the two
// NONE stores through a file-local inline rewind helper after the table store 158 (same code each: an inlined helper adds
// no block boundary). Diagnostics, each reverted at once: no NONE stores 372 (ECX still: the call result's AL keeps EAX
// held); the loop ignoring the call's result and testing the datum pointer 201 (2887 B, ECX: the NONE piece alone holds
// EAX); both together 385 (ECX); a label between the table store and the NONE stores, entered by a jump from the end,
// 626 (2907 B: NONE is hoisted into the table store's block, ECX); the two NONE stores typed unsigned through a cast of
// the fields' addresses 158 (same code: the constant's pieces do not follow its type).
// M3 lane 1 r190 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158; body
// unchanged). LEAD, match-only, 75 (2880 B; held as a patch). Its parts: `vector3f forward = {0.0f, 0.0f, 0.0f};` (the
// initialiser emits no code but names forward's three fields before direction's stores, the same effect as round 186's
// unused sum: the whole dot block becomes retail's) 180 alone; the far-and-slow test nested as `if (established ||
// !(far && slow)) { if (established) { bonus } positive = score > 0.0f; }` (one shared score test, the bonus laid
// after the far test as retail) 224 alone, 86 with the initialiser; plus `else positive = false;` on that test (retail's
// branch sense: the slow test jumps to the score test and falls to the jump to the negative arm) 75. Both the repeated
// established test and the redundant store are match-only. Left at 75: the head's address order, the players
// iterator's table register, the two written-out player searches (BLOCKED-BY 0x1c8180's file flags) and the positive
// arm's NONE case (retail lays it after the arm's closing jump and jumps back to the count store). Tried on the 86/75
// forms: the far-and-slow test as `!(d > 3.5f) || !(a < 0.5f)` 86, as `!(!established && ...)` 86 (same code), with
// `approach >= 0.5f` 185; the positive assignment as one `&&` expression 183, with `else positive = false` alone 180;
// the NONE case first 92 (86 form) / 81 (75 form), as an else-if chain 92, with the slot store in both arms 167 (2894 B),
// written on separate lines, the count read into a short, the two NONE-case stores swapped 75 each (same code).
// M3 lane 13 r181 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810 and the eleven retail callers of
// 0x1c8150/0x1c8180, all MATCH; control 158): lane 1 r190's 75 lead re-measured 75 (aligned 32); on it round 65's search
// recipe (both searches through ai_player_get/ai_player_index_get, `inline` on 0x1c8180's definition, a forceinline
// object_get_forward declaration) 363 at 2880 B (aligned 28); diagnostics, reverted: 256 unused initialised longs at the
// top on the lead 91 (head order now retail's, aligned 59), on the lead with the recipe 362 (aligned 27), 300 there 362.
// On that last form everything is retail's but the players table's register (ECX for EAX, which also moves the loop-top
// pad), the scratch rotation from the threshold's game-time load to the unit's forward copy (one step on), and the
// positive arm's NONE-case stores (retail keeps them after the arm's closing jump). Body unchanged.
// M3 lane 14 r183 (fast screen with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH each run; control 158,
// aligned masked diff rows 70): the visibility held in one named bool from the reference test (`reference == NONE ||
// ... >= 1`) 415 (2880 B, first difference +0x0); the first search's store cast `(short)p` 158 (same code); the
// threshold computed ahead of the score 163; the far-and-slow test written as `distance <= 3.5f || approach >= 0.5f`
// (diagnostic: it differs for NaN) 158; the decrease arm's count through a `short &` to the field 158 (same code).
// Body unchanged.
// M3 lane 11 r198 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH; control 158). Reading
// (allocator views, own words): the players table's memory-to-memory move takes the first register not live at the move,
// chosen after colouring; at our move EAX is live, held by a two-reference constant piece coloured EAX over the whole
// setup block, and code generation emits the move ahead of that piece's `or eax, -1`, so the piece spans the move instead
// of starting at its first store. Forms: the vehicle-type test written positively around the players loop, the reset in
// its `else` (one exit), 158 (same code); direction through the existing vector3d_from_points3d 164 (both earlier dots then
// take direction as their left operand: its fields, named inside the helper, become younger than velocity's and
// relative's, where retail needs forward older than direction and direction older than velocity); the positive arm with
// one count store shared by the NONE and decay cases (`short count = 0;`) 221 (the zero hoists above the slot test and the
// NONE case stores an immediate); the NONE case's clears chained, 0x31e first, 158 (same code); the unit's +0x1fc read as
// the typed `unknown1fc` 158 (same code). Body unchanged.
// M3 lane 15 r179 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740 and 0x25d810, all MATCH each run; control 158).
// Not kept (a condition fold, counted only with a byte match; held as a patch): the positive arm as `if (unknown31c != NONE && unknown31c != player_slot) continue;` then the NONE case's clears
// under `== NONE` and the decrement as its `else if` 149 (aligned 96 -> 90): the NONE case now jumps back into the
// decrement arm's count store and sits after the arm's closing jump, as retail. LEAD, match-only, 1 (2880 B, aligned 1;
// held as a patch) on lane 1 r190's 75 lead plus three parts: the vehicle type read at each of its three compares
// through a named definition pointer (the players table's memory-to-memory move then takes EAX and the loop head is laid
// out as retail: that move's register follows the code generator's EAX/ECX/EDX scratch rotation, which the single named
// type moved one step); both player searches through the existing 0x1c8180 and 0x1c8150 with `inline` on 0x1c8180's
// definition and a __forceinline declaration of the header's forward-vector helper here (as two other files have; all
// eleven 0x1c8180/0x1c8150 callers still MATCH; without that declaration the forward helper stays a call, 2706 B); and
// this arm form. The searches written out in 0x1c8180's shape instead (player NULL first, a long copy of the short
// index for its NONE test) score 10 like the calls (both before the arm form, aligned 7). Left: the head's
// `[eax + ecx + 0x58]`. Reading (operand ranks): the shared offset `(index & 0xffff) * 0x888` is a temporary ranked by
// its symbol number (0x702 here, times 0x20 = 0xe040), above the reloaded data pointer (a load at an offset, level 4:
// 0x8008); retail's data-first sum needs that number past 0x800, where the rank wraps. Diagnostic, reverted: 108
// unused initialised locals at the top MATCH on the lead (106 do not), so retail's body numbers about 256 more symbols
// than ours ahead of that temporary.
// Same code on the lead: the head's declarations in three other orders, the clear through the actor pointer. On the
// 75 lead: the type named beside a named definition, the type test as one negated `||`, the players table in a named
// local, 75 each (same code). Arm forms on the 10 lead: NONE case first 16, the slot store in both arms 123 (2899 B),
// the count read into a short 10, the own-slot case as `else if` with `else continue` 16. On this body: the vehicle form
// alone 363 (aligned 97, the loop head shifts one row), with the arm 363, with the arm and the written-out search shape
// 113 (aligned 65; not kept: a helper's body written out). A source-permutation search on the 1 lead (52 variants)
// found nothing lower.
// M3 lane 5 r284 (fast screens with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 158). Lane 15 r179's lead re-applied with its arm form: 1 (match-only, held as a patch). Reading (operand ranks):
// the head's shared offset is a temporary numbered 0x702, and that number moves only in steps of 64 with the function's
// whole symbol count; dead initialised locals at the top, at the end of the body or inside an expanded helper all move
// it alike (10 locals 0x702; 20 and 40 0x742; 60 0x782; 80 and 100 0x7c2; 106 still 1; 108 a byte MATCH), so retail's
// body numbers at least four more steps, about 250 symbols, than ours. Forms on the lead: the three hand-written dots
// through the existing dot3f 1 (same code; with 90 dead locals 24, so the three calls add fewer than about 7 symbols);
// the direction through vector3d_from_points3d 25, with the dots 18. Ablations of the lead: the forward initialiser
// dropped 191 (2882 B), the vehicle type in one named local again 363, `inline` dropped from 0x1c8180's definition 636
// (2847 B). Body unchanged.
// M3 lane 3 r349 (H2M_FAST, control 158). Not kept at review (the __forceinline declaration it needs is match-only)
// at 158, the same code: both written-out player-slot searches replaced by
// calls to the existing ai_player_index_get, with a __forceinline declaration of the header's forward-vector helper here
// (without it the two calls push that helper out of line: 653 at 2686 B, the second search alone through the getter the
// same 653). Forms on it: the first search's index held in a `long` 367, with the vehicle type read at each of its three
// compares through a named definition pointer 157; the player pointer started NULL ahead of a `long` index from the
// getter (0x1c8180's own statement order) 372, with that vehicle form 122 (LEAD, match-only: it writes 0x1c8180's body
// out around the getter call); the existing pointer getter called with a __forceinline declaration in this file 636
// (2846 B: it stays a call and the frame grows to 0x84); the short index with the vehicle form 363.
// M3 lane 1 r205 (fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, MATCH each run;
// control 158; body unchanged). Lane 5 r284's one-row lead re-applied: 1 (the head's `[offset + data + 0x58]` for
// retail's `[data + offset + 0x58]`). What sets that row, from the final operand sort: the shared actor offset is a
// compiler temporary numbered after this function's own intermediate code (rank 0x1e040), and the reloaded pool data
// ranks by its global's order of first mention, 0x10008 + 0x4000 x ((id >> 1) & 3) (0x18008 here, 0x1c008 at most), so
// no order of the globals lifts the data above the temporary: only the temporary's number wrapping does (four more
// 64-entry blocks of intermediate code), or five blocks fewer with the pool mentioned seventh or eighth. Diagnostics
// on the lead (not source, reverted): 108 dead initialised locals in this body MATCH (re-measured); 300 unreferenced
// file-scope objects 1; 300 unused prototypes 1; 120 dead initialised locals in the function ahead of this one 1 (so
// only this body's own code and its expanded callees count). Forms on the lead: the actor's offset in a named local
// for the first lookup 1 (the same code: the second use still goes through a temporary); the iterator's start written
// through that local 703 (2864 B, no reload of the pool data). Lead not applied (every part of it is match-only).
// The contact-head address still has its base and index reversed. Distance grades give
// 631 with the outer band first, 530 with the qualified inner band first, and 619 with
// the view applied after classification. Counting physical and shared-target paths apart
// gives 620, nesting the inner count 642, and publishing both from the inner path 631.
// Rejecting missing or weaker views first gives 158. Sampling strength once gives 403.
// Clearing an ineligible facing score gives 262, and gating its contribution gives 235.
// M3 lane 5 r290 (fast screen with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 158; the held lead re-measured 1, its one row the head's `[offset + data + 0x58]`). What that row
// follows (diagnostics on the lead, each reverted at once): 107 dead initialised locals at the top leave it, 108 give
// the byte match; `actor = actor_get(actor_index);` repeated after the first lookup leaves it up to seven times and
// matches from eight; the same lookup written without the inline getter needs 16; eight repeats just ahead of the
// players loop match as well. So the base and index order follows the amount of intermediate code ahead of the shared
// offset's temporary (one inline getter instance is worth about 13.5 dead locals), and retail's source carries about
// eight getter instances' worth more than the lead. Forms on the lead: the props loop as a `for` with the iterator's
// start in its init clause 1; the enemy test through the real 0x1df560 (`inline` on its definition, it and three
// callers still match) 1; the vehicle guards nested positively around the players loop with one reset in the else 1;
// the players loop as a `for` holding the three iterator stores 1; the three written dots through dot3f 1; the game
// time through the real getter 0x146650 1; those two together 1 (the same code each); `data` from its own actor
// lookup 681 (two actor pointers stay live); the lead without the `__forceinline` declaration of the forward-vector
// helper 746 (2706 B, the helper stays a call: one counted `for` ahead of it leaves it a call, two expand it, and
// main's two written-out searches are those two loops). Body unchanged; the lead stays held as a patch.
// GA r71 (32 fast trials with 0x26be00/0x26be30/0x25d690/0x25d740/0x25d810/0x1c8180/0x1c8150, all MATCH; control 158;
// body unchanged): no-`positive` scoring block (`if (visible || established) { if (!established) { if (distance > 3.5f &&
// approach < 0.5f) score = 0.0f; } else { bonus } }` + `if (score > 0.0f)`, no repeated `established` and no redundant
// store): 224 alone on main, 86 (`2880 B`, `mk=28`) with `forward = {0,0,0}`, and 34 (`2880 B`, `mk=4`, ONLY `+0x5c` and
// `ja neg; jmp` vs `jbe score; jmp neg` left) with `ai_player_index_get` x2 + `__forceinline object_get_forward` +
// `vehicle_def` + positive-arm reorder (no `src/ai.cpp` edit needed; nested `if`, ternary, and `bool keep` tie at 34,
// reversed ternary 143, `if (established)` first 144, `positive` in both arms 162 at `2889 B`, `mk=5`). Without
// `forward = {0,0,0}`, `vector3d_from_points3d` + `dot3f` x3 reaches `mk=5` (178 at `2889 B`, sums `i,k,j`);
// `forward = *g_4687a4` and `vector3f_assign` stay `112` (`mk=27`). Adding real existing helpers (`event_player_get` x2,
// `function_146650()`, `dot3f` x3) gives 158 on main and 144/162 on leads (`+0x5c` still unchanged). NOT kept: match-only.
// GA r73 (30 fast trials across 3 batches with 0x26be00/0x26be30/0x25d690/0x25d740/0x25d810/0x1c8180/0x1c8150, all MATCH;
// control 158; body unchanged): `bool allow = true; if (!established) { if (distance > 3.5f && approach < 0.5f) allow =
// false; } else { ... } positive = allow && score > 0.0f;` (and `bool reject = false;` twin) eliminates both the repeated
// `established` test and the redundant `else positive = false;` store while reaching `1` (`2880 B`, `mk=0`, only `+0x5c`
// left) on the match-only `ai_player_index_get` x2 + `__forceinline object_get_forward` + `forward = {0,0,0}` +
// `vehicle_def` + positive-arm reorder lead (no `src/ai.cpp` edit needed; `allow` alone on main 215, + `forward = {0,0,0}`
// 75, + `vehicle_def` + positive-arm reorder without `ai_player_index_get` 354, without positive-arm reorder 10, without
// `forward = {0,0,0}` with `vector3d_from_points3d` + `dot3f` 17). Adding real existing inline helpers (`event_player_get`
// x2, `function_146650()`, `dot3f` x3, `real_to_long` x2) stays `1` (`mk=0`; + `vector3d_from_points3d` for `direction` 18;
// + `prop_node_view` / `countdown_prop_view` / `prop_node_state` x2 / `object_header_get` x3 / `prop_node_get` x3 all `1`),
// and diagnostic dead-local counts (reverted) show `event_player_get` x2 cuts the `+0x5c` wrap threshold from 108 down to
// 76 (74 -> 1, 76/78/80 -> MATCH; without `event_player_get` 80 -> 1; without `dot3f` 80 flips `+0x5c` at `sc=34`; extra
// replacements of already-inline getters still need > 65). NOT kept: match-only.
// M3 lane 15 r195 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 158; lane 5 r284's lead patch re-applied: 1). On main: the two rounded tick counts through a file-local
// seconds-to-ticks helper (the per-file idiom of six other files) 158; that plus the two 0x1fb7e0 unit arguments through
// event_player_get and the game time through 0x146650 158 (same code each); the unit arguments through
// `event_player_get(player->player_index)` 505 (2845 B: retail indexes the player table again); a `__forceinline`
// declaration of the forward getter alone 158 (same code). On the lead: the greeting and vehicle phases as inline steps
// with their own actor lookup 762 (2974 B), the vehicle phase alone 642; the steps taking the caller's actor pointer 1.
// Dead-local readings on the lead (diagnostic): with the three helpers above the wrap needs 70 < K <= 76 locals (76
// MATCH), so they add under six locals' worth; with the two steps taking the actor pointer K=60 still gives 1. Body
// unchanged; the lead stays held as a patch.
// GA r76 (74 fast trials across 7 batches + plain LTCG check with all 33 functions in this file, 7 peers, and 3 layout
// flippers MATCH; control 158 -> 17 at 2880/2880 B, mk=0): dropped `bool positive` and `if (visible || established)`
// cleanly by clearing `score = 0.0f` inside `if (visible)` when `!established && distance > 3.5f && approach < 0.5f` and
// testing `if (score > 0.0f)`, paired with `byte *vehicle_def`, `ai_player_index_get` x2, `__forceinline` redeclaration of
// `object_get_forward`, `vector3d_from_points3d` for `direction`, `dot3f` x3, and the positive-arm reorder (zero dead
// stores, zero flags, zero `src/ai.cpp` edits). Ablations on that body: drop `vector3d_from_points3d` 191 (2882 B),
// drop `dot3f` 205 (2882 B), drop `__forceinline object_get_forward` 779 (2692 B), drop `vehicle_def` 363, drop
// positive-arm reorder 26 (`mk=6`), add `event_player_get` x2 + `function_146650()` + `real_to_long` x2 17, swapped
// `dot3f` args 17, `countdown_prop_view`/`prop_node_state` 17. Other clean scoring forms tested: `established || !(...)`
// guard 50 (`mk=1`), `positive = false` else-arm 17 (`mk=0`), uninitialized `positive` 25 (`mk=2`), ternary/combined-and
// forms 151/155/158, `else if (...) score = 0.0f` outside `if (visible)` 191 (2853 B) / 160 (with `visible || established`).
// Diagnostics (reverted): on the `positive = false` twin + `event_player_get`/`0x146650`/`real_to_long`, 76 dead locals
// hits 0 (MATCH, 2880 B); five inline helpers right above the function + 10/20/48 dead locals flips all 16 `dot3f` lines
// (`sc=1`, only `+0x5c` left). Best form 17 (plain LTCG confirmed), held by machine 3: it rests on the
// `__forceinline` redeclaration (779 without it, measured by machine 3), accepted only with a byte match.
// M3 lane 13 r200 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 158, aligned 70). Forms on main: the props loop's record test through the looked-up `prop` (one lookup
// fewer) 653 (2845 B); the view test joined to the state test (`node->state >= 1 && view`, no `continue`) 158 (same
// code); the level test as `best_level < level` 160; the strongest test with `view != NULL` 158 (same code); the
// players iterator's two NONE stores in the other order 160. Body unchanged.
// M3 lane 2 r200 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 158; lane 5 r284's one-row lead re-applied: 1; 106 dead initialised locals 1, 108 MATCH, as recorded).
// Symbol weight of candidate forms on the lead (diagnostics, reverted): the character settings through a file-local
// getter with its own actor lookup 410 (that lookup is not merged); 0x26be00's lookup through the existing actor_get
// (`actor->first_prop_index`, 0x26be00 still MATCH) 1, still 1 with 106 dead locals (a getter inside an expanded
// callee adds under two locals' worth); the AI-player slot through a file-local `&g_4f55cc[index]` getter at its three
// uses 1 (104 dead locals still 1); the integer tick counts through one file-local helper 1; the two rounded tick
// counts through a file-local seconds-to-ticks helper 1 (the same code each); those three with event_player_get at
// both unit arguments and 0x146650 for the game time: 40, 60 and 70 dead locals still 1; the vehicle definition
// through a file-local getter 1, with event_player_get and 60 or 68 dead locals still 1. event_player_get at both
// sites: 72 dead locals 1, 76 MATCH; at the first site only: 76 MATCH, 80 23 (first +0x638, another row's window), 84
// MATCH. Only getters holding a whole pool lookup carry weight (about 16 locals each); with both event_player_get
// calls about 76 locals' worth is still missing on the lead. Body unchanged.
// M3 lane 7 r277 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 158, aligned 96). Kept (identical code, 158): the three dot products through dot3f in place of their
// written-out k, j, i sums, and the elapsed-time test reading the game time through 0x146650. Also identical: the two
// 0x1fb7e0 unit arguments through event_player_get (not kept: it needs that header included here). Forms on main: the
// direction through vector3d_from_points3d 164, with the dots 196 (aligned 71); the slot search through
// ai_player_index_get 653 (2686 B: the forward-vector helper then stays a call), both searches through it 653; the
// scoring block without the `positive` flag (the score cleared inside the visible arm when not established, far and
// slow, then `if (score > 0.0f)`) 215 (aligned 70), with the dots 215; that with the direction call and the vehicle
// definition read at each use 354 (aligned 51), plus the positive arm's NONE case first 354 (aligned 45); the flag-free
// block with the vehicle definition 362 (2882 B), with the dots as well 362. The positional count rises in each because
// the players loop keeps main's search shape, where retail's is 0x1c8180 expanded (BLOCKED-BY 0x1c8180's file flags).
// M3 lane GB r79 (30 clean + 9 diag fast trials, plus plain LTCG confirm with all 33 in-file functions, 7 external peers
// and 0x185be0/0x1c4590 MATCH; control 158, 2880/2880 B, +0x5c, al=96, mk=54): KEPT 158 -> 149 (-9 plain, 2880/2880 B,
// +0x5c, al=90, mk=48) by flattening the positive arm's slot check (`if (actor->unknown31c != NONE && actor->unknown31c !=
// player_slot) continue;` ahead of `if (actor->unknown31c == NONE) ... else if (...)`), matching all 17 instructions of
// retail's positive arm and its tail-merged count store verbatim. Other clean forms on main: flag-free `score = 0.0f` 215
// (`al=70, mk=34`), + positive-arm reorder 215 (`al=64, mk=28`), + `byte *vehicle_def` 365 (`al=67, mk=25`), +
// `vector3d_from_points3d` for `direction` 354 (`al=45, mk=19`); `player = NULL` ahead of loop 1 with `short` index 350,
// single `long` index 367 (`+ real_to_long` 367), direct `player = &g_4f55cc[p]` 369; `ai_player_index_get` at site 1 /
// both without `__forceinline` 780 / 779 (2692 B, `object_get_forward` drops out of line); `prop_get` as file-local inline
// + `long` seconds-to-ticks + the tag-data lookup + `data_iterator_init` + `event_player_get` + `real_to_long` 158 (same code).
// Match-only lead (NOT kept: widens loop 1's `short` index through a `long` copy around the hand-written `0x1c8180` loop):
// `player = NULL` ahead of loop 1 + `long` index copy + `vehicle_def` + `vector3d_from_points3d` + `score = 0.0f` +
// positive-arm reorder reaches 17 (`2880/2880 B, al=19, mk=14`, + `event_player_get`/`real_to_long` 17; without
// `vector3d_from_points3d` 191) with zero `__forceinline` and zero edits outside this file. On GA r76's 17 form (also
// match-only): index-first `actor_get` 17; `event_player_get` + `real_to_long` 17; file-local inline `prop_get` 17;
// 2-level `pool_datum_get` variants 17; `short`-returning int ticks 496 (`al=23`); `long`-returning int ticks +
// the tag-data lookup + `data_iterator_init` + `max_real` 17; `positive = false` twin with inline `prop_get` / 2-level 197.
// Diagnostics (reverted) on GA r76's 17 form + `event_player_get`/`real_to_long`: inline `prop_get` keeps the exact same
// `+0x5c` dead-local wrap threshold (`d44/d56 -> 1`, `d68 -> 11`, `d76 -> 0 MATCH`, same as without inline `prop_get`),
// while 2-level `pool_datum_get` cycles the `dot3f` rows (`d16/d56/d76 -> 1`, `d36 -> 17`) with `+0x5c` still unflipped.
// M3 lane GC r18 (22 compiled untried fast trials across 2 batches + plain LTCG confirm with all 32 other in-file
// functions, 7 external peers and 0x185be0/0x1c4590 MATCH; control 149, 2880/2880 B, +0x5c, al=68, mk=26): KEPT
// 149 -> 82 (-67 plain, 2880/2880 B, +0x5c, al=39, mk=7) by replacing hand-written `direction` subtraction with
// `vector3d_from_points3d(&point, &actor->position, &direction)` and dropping `bool positive` / `if (visible ||
// established)` in favor of clearing `score = 0.0f` inside `if (visible)` when `!established && distance > 3.5f &&
// approach < 0.5f` and testing `if (score > 0.0f)`. The entire scoring block, positive/negative arms, retain check, loop
// bottom and both epilogues now match retail verbatim (137 consecutive instructions, `mk=0` from the dot3f block to the
// end). Other untried forms on 149: `player = NULL` hoisted ahead of loop 1 (short index) 365 (`al=71, mk=26`), direct
// `player = &g_4f55cc[p]` 373 (`al=82, mk=35`), with clean `score = 0.0f` 368 (`al=68, mk=22`), single `long` index 367
// (`al=77, mk=30`), `real_to_long` + typed `state->unknown62`/`view->unknown3c`/`unit->unknown1fc` 149 (same code),
// `positive = score > 0.0f` inside `if (distance < 15.0f)` without `if (visible || established)` 215 (`al=56, mk=15`).
// Follow-up trials on the kept 82 form: `event_player_get` x2, `real_to_long` + typed fields, `s_player_datum`,
// `object_header_get` x3, all combined, swapped `dot3f` args, and `for`-header players iterator all 82 (same code);
// `else if (distance > 3.5f && approach < 0.5f) score = 0.0f;` after `if (established)` 232 (2851 B, `al=55, mk=17`);
// `score` declared inside `if (unit->unknown1fc == NONE)` 100 (`al=43, mk=9`). On GA r76's match-only 17 form: adding
// `event_player_get` x2 + `s_player_datum` + `real_to_long` + typed fields + `object_header_get` x3 stays 17 (`al=16,
// mk=0`); adding `forward = {0,0,0}` on top gives 18 (`al=16, mk=0`, `vector3d_from_points3d` still `i,k,j`).
// M3 lane 1 r219 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, MATCH each
// run; control 82, aligned 44 rows, 10 with registers masked: the head's address order, the players loop's search and
// the dot rows). The one-row lead rebuilt on this body (`inline` on 0x1c8180's definition, its call and
// ai_player_index_get for the two searches, the always-inline declaration of object_get_forward, the vehicle
// definition named, `forward = {0, 0, 0}`): 18 at 2880 B (no row left with registers masked: the head and the dot rows'
// component order), match-only as before. Diagnostics on it (unused initialised locals, removed at once): 1 extra 18,
// 2 or 4 extra 1 (the dot rows become retail's; only the head is left), 76 extra 1, 108 extra MATCH, as recorded; the
// same 108 placed in another function of this file, ahead of this one (0x2640c0) or after it (0x2641c0), 18 each, so
// the count that decides the head is this function's own; the events header included without a use, 76 extra 1 and 108
// extra MATCH (an include alone carries no weight). Forms on that lead: the iterator's datum index named and passed
// to both searches 18 (same code); event_player_get at both unit arguments 18 (same code); the tick rate named as a
// real and used at both rounded counts 150 (2881 B), with the datum index named 133. On this body: 1, 2, 3, 4 or 6
// unused locals 82 each (the dot rows do not move here), the tick rate named 378, event_player_get at both unit
// arguments 82 (same code). Still BLOCKED-BY 0x1c8180's file flags, and the head by this function's own symbol count
// (about four 64-number steps short on the lead). Body unchanged.
// M3 lane GA r86 (16 compiled fast trials + 6 diagnostics with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810,
// 0x1c8180 and 0x1c8150, all MATCH each run; control 82 at 2880/2880 B, +0x5c, al=215, mk=11): on 82, `byte
// *vehicle_def` with `vehicle_type` 82, `forward = *g_4687a4` 82, two-use `vector3f const *unit_vel = &unit->velocity`
// 82, existing header getters (`event_player_get` x2 + `real_to_long` x2 + `handler_object_get` x3, and +
// `actor_datum_get` x2) 82/82 (all same code); `forward = { 0.0f, 0.0f, 0.0f }` 83; `s_ai_player *player = NULL` ahead
// of loop 1 364 (`+ players.datum_index` before `index` + `vehicle_def` 366); direct `*(short *)(vehicle_def + 0x1f0)`
// without `vehicle_type` 354 (`mk=6`, with early `player = NULL` 350, `mk=7`); `ai_player_index_get` at site 2 alone
// 651 (`2689 B`: drops `object_get_forward` out of line). On the match-only `17` lead (`ai_player_index_get` x2 +
// `__forceinline object_get_forward` + direct `vehicle_def`): adding `event_player_get` x2 + `real_to_long` x2 +
// `handler_object_get` x3 + `actor_datum_get` x2 stays 17 (`mk=0`; keeping `short vehicle_type` shifts to 363, `mk=3`,
// with/without `unit_vel` or on the `long`-widened lead), and dead-local diagnostics (`d40/d56/d68 -> 1`, `d76 -> 0
// MATCH`) show wrapping already-inline `object_get`/`actor_get` adds 0 symbols toward the `+0x5c` wrap threshold
// (still 76). Body unchanged at 82; still BLOCKED-BY 0x1c8180's file flags and `+0x5c` symbol count.
// M3 lane 16 r244 (fast screens with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 82). On this body: the two event counts assigned in an if/else on the settings (no defaults first) 518 (2862 B);
// the prop test reading the loop's `prop` local 652 (2846 B); the prop lookup moved inside the state test 92; the iterator
// index read at its two uses (no `index` local) 82 (same code); the state lookup ahead of the view lookup 106. Lane 1 r219's
// lead re-measured 18, every other caller of 0x1c8180 still MATCH in the reduced image (0x1bbc00, 0x1bbcc0, 0x1bbf40,
// 0x1c9c80, 0x25c050, 0x267840, 0x267c50, 0x26ba60). Diagnostics on it (unused initialised locals, removed at once): 78 to
// 102 extra 1, 108 MATCH, and 108 or 300 placed at the end of the body or ahead of the players loop MATCH as well, so the
// count is the whole function's. The head's shared slot offset sorts by its symbol block: 102 extra locals move it three
// blocks of 32, 108 four, and the fourth wraps it below the reloaded table pointer (retail's operand order). The lead still
// needs about 100 more symbols (or 13 blocks fewer); no natural form found. Body unchanged.
// M3 lane GB r87 (14 compiled untried fast trials + 4 diagnostics across 2 batches with 0x26be00, 0x26be30, 0x25d690,
// 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150 all MATCH; control 82 at 2880/2880 B, +0x5c, fr 0x80; body unchanged).
// Clean forms on 82: declaring the 5 unit vectors at block top in retail frame order 82, `actor_prop_view_get(actor_index)`
// 82, positive nested `unknown31c` guard 82, positive `if (distance > 0.0f)` wrap 82, `direction` first in `dot3f` sites
// 1 and 2 82, renaming `direction` 82 (all same code); `players` iterator `datum_index, index, data` 83, `data, datum_index,
// index` 84; `established`/`retain` after `distance` check 97; manual `relative` subtraction 101 (`2881 B`); `relative`
// before `velocity` 248; `relative` from local `velocity` 262; `bool visible` initialized at `reference` check 420
// (`fr 0x7c`); `switch (vehicle_type)` 679 (`2689 B`: drops `object_get_forward` out of line). Diagnostics on 82 (reverted):
// `d32`/`d64` dead initialised locals stay `82`, `d96` flips all 16 `dot3f` rows to retail's `k, j, i` (`66`), and `d112`
// also flips `+0x5c` (`65`, first diff `+0x428`), confirming both the 16 `dot3f` rows and `+0x5c` on 82 are the same
// symbol-count wrap.
// M3 lane 7 r283 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 82, 10 rows with registers and offsets masked, all in the players loop's start and first search:
// retail sets the pointer NULL, compares the short index in 16 bits, then sign-extends it again for the multiply).
// Forms on this body: the player pointer as one conditional expression on the short index 97; the iterator's data
// stored after its two NONE stores 84; the unit index read ahead of the player test 84; the two NONE stores chained
// 84 (the same 10 masked rows); the threshold held in a `short` with no casts at its two compares 82. Body unchanged.
// M3 lane 8 r291 (fast screen with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH;
// control 82): declaration places and local names at the top, none of which moves the symbol count the +0x5c operand
// order and the dot rows follow: the node iterator declared first 82; the node index read from the iterator at each use
// 82; the two node results declared separately 82; the entry pointer declared ahead of the iterator's first call 82; the
// byte view of the actor declared ahead of the node results 82 (same code each). Body unchanged.
// M3 lane 5 r305 (fast screen with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 82 at 2880 B). What weighs in the symbol count the dot rows and the +0x5c head follow, measured
// with unused initialised locals at the top (diagnostics, removed at once). The scale on this body is not one
// threshold: 72 extra 82, 74 extra 78, 76 extra 89, 78 to 96 extra 66 (all sixteen dot rows retail's), so the rows sit
// in three windows two locals apart. Against the 72 mark: one more local initialised from an actor field 78, four 89
// (one local each); one initialised by a second actor_get of the same index 78, four 88 with the head's base and index
// in retail's order (first difference +0x428) but the dot rows out of phase; one from a conditional or from an `&&`
// 78; one zero-initialised vector 66 (at least six locals' worth); four locals renamed to names 120 characters longer
// 82 (names carry no weight); with 80 extra, one unused 64-element array or a record of one 80: 66 (no more than the
// 80 alone). Without extra locals: one to eight unused actor_get results 82 (same code); `data` taken from a second
// actor_get instead of the actor pointer 681 (first +0x13).
// Zero initialisers on this body's own vectors (each a dead store, so match-only at best): `forward` 83 (as
// recorded), `direction` 215, `relative` 92, `direction` and `relative` 215, `forward` and `direction` 66 (2880 B: the
// sixteen dot rows become retail's with no extra local; the head and the players loop are left), all three 66. Not
// kept: the gain comes from the symbol count through stores that emit no code. Lead: on the one-row lead the same two
// initialisers should stand in for the two to four extra locals its dot rows needed. Still BLOCKED-BY 0x1c8180's
// file flags, and the head by this function's own symbol count. Body unchanged.
// M3 lane 8 r294 (fast with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180, 0x1c8150 and the eleven other
// callers of 0x1c8180/0x1c8150, all MATCH each run; control 82). Lane 15 r179's recipe re-measured on this body without
// its dead store and arm change: the vehicle type read at each of its three compares through a named definition
// pointer 354 alone; both searches through the existing 0x1c8180/0x1c8150 with `inline` on 0x1c8180's definition 643
// (2691 B: the forward helper stays a call), with a __forceinline declaration of the forward helper here 363; all three
// together 17 (2880 B; left: the head's +0x5c operand order and the sixteen dot rows), the same with the slot search
// kept as this body writes it 17. Not kept: `inline` on 0x1c8180's one definition is match-only. Diagnostic on that
// 17 form, reverted: `forward` and `direction` zero-initialised (dead stores) 1, only the head left. A dummy function
// with 160 initialised locals placed just ahead of this one, static or external, leaves this body at 82, so the
// symbol count the head follows is this function's own (with its inlined helpers), not the file's. Body unchanged.
// M3 lane GC r34 (20 compiled untried fast trials across 2 batches with 13 matched peers all MATCH each run; control
// 82 at 2880/2880 B, +0x5c, al 26, mk 10; body unchanged): all real existing inline header helpers combined
// (`event_player_get` x2 + `prop_node_view` + `prop_node_get` x3 + `object_header_get` x3 + `real_to_long` x2 +
// `actor_prop_view_get`) 82/82 (same code: does not reach the dot3f or +0x5c symbol-count threshold); `s_player_iterator`,
// `s_player_datum` local, nested second greeting check, reversed `strongest` compare, `decrease` ternary, and ternary
// `approach` max all tie 82 (same code); `greeting_slot` local 86; chained `unknown31e = unknown320 = 0` 88;
// `vector3f_assign` for `relative` 100 (2884 B); flat `&&` first greeting 101; direct `retain = !(...)` 130 (2883 B,
// mk 9); combined `very_close` if 264; component/`vector3f_assign` `velocity` copy 276 (2900 B); direct `player =
// &g_4f55cc[p]` loop 372; nested positive vehicle early-out 430 (2840 B); combined `||` `close` 618 (fr 0x7c). Still
// BLOCKED-BY 0x1c8180's file flags and the symbol count for +0x5c and the 16 dot3f rows.
// M3 lane GA r103 (20 compiled untried fast trials across 2 batches with all 13 matched peers MATCH throughout;
// control 82 at 2880/2880 B, +0x5c; body unchanged): typed `s_actor_view` fields (`unknown054`, `unknown328`,
// `prop_index`), inverted greeting elapsed `if`/`else`, negated `||` `vehicle_type` guard, `else if (actor->unknown31c
// == player_slot)` branch, and `if (node->state >= 1 && view)` without `continue` all tie 82 (identical 2880 B code);
// `facing` declared before `approach` 84; `vehicle_type` `4, 0, 1` order 87; `threshold` before `score` 87; `short`
// search loop counters 94 (`2884 B`); inline `decrease` ternary 184; `approach > 0.5f` before `distance < 2.5f` 196;
// explicit `(k+j)+i` dot sums 221; reusing `state->unknown5e` 351 (proving retail calls `function_25d690` twice);
// `player_slot` loop before `player` loop 366; pointer walk in loop 1 385 (`2864 B`); `visible` initialized from
// `reference` expression 420 (`+0x0`); `retain` declared before `if (score > 0.0f)` 422 (`2890 B`); swapped
// `team_is_enemy` + `4.0f` 426; combined single vehicle early-return 430 (`2840 B`); `for`-loop props walk 758
// (`2929 B`). Still BLOCKED-BY 0x1c8180's file flags and the symbol count for +0x5c and the 16 dot3f rows.
// M3 lane GB r103 (20 compiled untried fast trials + 2 diagnostics across 2 batches with all 13 matched peers MATCH
// each run; control 82 at 2880/2880 B, +0x5c; body unchanged): `player_table_index >= 0`, dropping `entry`, nested
// `if (view)` inside `state >= 1`, `real_bounds *settings` without `elapsed`, `basis_dot_xzy` x3, and new-to-file
// header getters (`event_player_get` x2 + `actor_moving_get` x2 + `moving_object_get` x3 + `s_player_datum *`, with
// or without `real_to_long` x2) all tie 82 (same code); swapped `||` in negative retain 94; 3-way positive arm 175
// (`2891 B`); two-use `within_range` bool 223; direct `<= 0.0f`/`<= 3.5f` compares 265 (`2881 B`); `if` lookup for
// `other` 299; hoisted `player = NULL` + single `long player_table_index` 364 (+ `vehicle_def` 367, + `long
// player_slot` 368 at `2890 B`); `long player_slot` alone 369 (`2900 B`); `long first, second` 491; initialized
// `close` + `if` `very_close` 587; `do ... while` search loops 778 (`2689 B`, drops `object_get_forward` out of line).
// On GB r79's match-only single-file 17 lead: adding `event_player_get` + `actor_moving_get` + `moving_object_get` +
// `s_player_datum *` stays 17 (`d40` 13, `d76` 0 MATCH, reverted: replacing already-inline `actor_get`/`object_get`
// adds 0 symbols beyond `event_player_get`'s 76-local threshold). Still BLOCKED-BY 0x1c8180's file flags and symbol
// count for +0x5c and the 16 dot3f rows.
// M3 lane GA r109 (17 valid compiled untried clean single-file fast trials across 2 batches with all 13 matched peers
// MATCH throughout; control 82 at 2880/2880 B, +0x5c, al=44, st=26, mk=10; body unchanged): dropping `byte *data`,
// `(long)` cast in loop-1 check after loop 1, positive nested vehicle guards around players loop, twice-inlined
// `dot3f(&relative, &direction)`, and prefix `++i` without `(short)` cast in loop 2 all tie 82 (identical code);
// nested shared-target `my_prop`/`other_prop` 84 (`al=46, mk=12`); symmetric `elapsed == first && player_index != NONE`
// 101 (`mk=11`); De Morgan `retain = (<= && >=)` 130 (`2883 B, al=43, mk=9`); `if/else` `decrease` 202; outer
// `if (!established) ... else` 228 (`2855 B`); `if (...) very_close = true` 264 (`&&` init 614); loop-1 `long ai_idx`
// ternary 363 (`mk=8`) and hoisted `player = NULL` + `ai_player_get` body without `vehicle_def` 363 (`al=40, mk=3`);
// outer `player->player_index != NONE` 456; direct `function_1df560` call 503 (`2800 B`); four explicit dword clears
// replacing `memset` 687 (`+0xe`). Still BLOCKED-BY 0x1c8180's file flags and symbol count for +0x5c and the 16 dot3f rows.
// M3 lane GA r113 (17 compiled untried clean single-file fast trials with all 13 matched peers 0x26be00, 0x26be30,
// 0x25d690, 0x25d740, 0x25d810, 0x1c8180, 0x1c8150, 0x266540, 0x2662f0, 0x267180, 0x2672e0, 0x267700 and 0x267770
// MATCH every run, 0 caveats; control 82 at 2880/2880 B, +0x5c, fr 0x80; body unchanged): loop-1 post-inc `p++`,
// loop-1 `(short)p` cast, nested `if (player) { long unit_index = ...; if (unit_index != NONE) ... }`, greeting
// `+= 1` then read `elapsed`, nested `if (!established) { if (...) score = 0.0f; }`, and explicit `score = score + ...`
// in established arm all tie 82 (identical 2880 B code); bottom-reset chained `unknown31e = *(short *)(data + 0x320) = 0`
// 84 (2880 B); explicit `if/else` for `player` pointer 97 (2880 B); explicit `i+j+k` dot sums 221 (2880 B); direct
// `distance <= 0.0f` alone 267 (2880 B); `bool established = false; if (...) established = true;` 342 (2880 B, `+0x35`);
// one shared `goto` target for the two vehicle guards 400 (2862 B); `best_node = index` before `best_level = level`
// 411 (2880 B); split `unknown26c`/`unknown018` vs `team_is_enemy` guards 414 (2892 B); nested `actor->unknown086 < 8`
// greeting guard 510 (2880 B); single-expression `bool close = ... || ...` 618 (2880 B, `+0x0`, fr 0x7c); `while` search
// loops 651 (2689 B, drops `object_get_forward` out of line). Still BLOCKED-BY 0x1c8180's file flags and symbol count
// for +0x5c and the 16 dot3f rows.
// M3 lane 4 r321 (fast with the thirteen peers above, all MATCH each run; control 82; with registers masked only the
// players loop's two searches differ). The AI player pointer as one conditional-expression initialiser 97; the
// iterator's datum index named and used by both searches 82 (same code); the player's unit index read once ahead of
// the player test and used in it 84; `visible` declared after the 0x25d810 lookup 101; the strongest-node comparison
// with the actor's field first 83. Body unchanged; still BLOCKED-BY 0x1c8180's file flags and the head's symbol count.
// M3 lane 11 r223 (fast screen with the thirteen peers above, all MATCH each run; control 82, aligned 44 rows, 11 with
// registers masked). The held lead rebuilt on this body (`inline` on 0x1c8180's definition, its call and
// ai_player_index_get for the two searches, the always-inline declaration of object_get_forward, the vehicle
// definition named) 17, with `forward` and `direction` zero-initialised 1 (only the head's base and index order). The
// sort that orders that address has the shared slot offset as temporary 0x702 (weight 0xe040) above the reloaded
// table pointer (0x8008), as recorded. Diagnostics on the one-row lead, each removed at once, on where the missing
// symbols can come from: same-file `static inline` copies of 0x26be00/0x26be30, of 0x25d690/0x25d740 and of all four
// in place of the cross-file ones 1 each (17 without the two initialisers: an expanded helper counts the same from
// either file); 300 file-level variables, static or external, all read by another function ahead of this one 1 each;
// 150 extra functions with a variable each ahead of this one 1; 160 comparison statements with no effect 1 (they
// never reach the optimizer); twelve unused actor_get calls as bare statements 1; one constant-false `if` block
// holding sixty calls 23 (first difference +0x638: the head's order becomes retail's and another row's window
// opens, as with 80 unused locals). So the count is this function's own and compiled-out blocks under a
// constant-false test do feed it: retail's body most likely carried such blocks, which no kept form can supply.
// Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this function's own symbol count.
// M3 lane GB r119 (12 untried compiled clean single-file fast trials with all 13 matched peers 0x26be00, 0x26be30,
// 0x25d690, 0x25d740, 0x25d810, 0x1c8180, 0x1c8150, 0x266540, 0x2662f0, 0x267180, 0x2672e0, 0x267700 and 0x267770
// MATCH and 0 caveats every run; control 82 at 2880/2880 B, +0x5c, fr=0x80, al=26, mk=10; body unchanged): nested
// `visible` guard, `approach < value`, and nested bonus increment check all tie 82 (same code); `threshold` before
// `score` 87 (2880 B); direct `distance <= 3.5f` alone 185 (2882 B); two-use local for the greeting wait 215 (2880 B);
// nested `if (view)` with `strongest` before `strongest_node` 240 (2880 B); compound `&&` loop conditions without
// `break` in loop 2 (`365` at 2881 B) and loop 1 (`367` at 2880 B); aggregate `players` iterator init 377 (2884 B,
// mk=9); `close` initialized from `< 8.0f` 600 (2894 B); calling `ai_player_get` at site 1 alone 835 (2651 B, fr=0x84,
// stays out of line and drops `object_get_forward` out of line). Still BLOCKED-BY 0x1c8180's file flags and symbol
// count for +0x5c and the 16 dot3f rows.
// M3 lane 15 r211 (fast screen with the thirteen peers above, all MATCH each run; control 82). Declaration and
// statement orders not listed above: `very_close` declared ahead of `close` 400; `best_level` declared first 82 (same
// code); the distance test ahead of the `established` and `retain` initialisers 97; `retain` declared after `visible`
// 89; `facing` and `approach` as two declarations, `facing` first, 84. Body unchanged; still BLOCKED-BY 0x1c8180's file
// flags and this function's own symbol count.
// M3 lane 5 r311 (H2M_FAST with the seven peers 0x26be00 to 0x1c8150 above, all MATCH each run; control 82, aligned 44,
// register-masked 10). Of the 82 rows, seven are branches to the tail one byte off and most of the rest are
// relocation rows after that byte: the players loop's table pointer goes through ECX (six bytes) where retail loads
// EAX (five), which also moves the loop pad. Forms: `player->player_index` at both greeting call arguments 504 (2846
// B); the players iterator declared at the top 82 (same code); `entry` declared in the `while` condition 82 (same
// code); `long level` 626; the hold counter's two increments as one `+= approach < 0.0f ? 2 : 1` 149; a `short`
// counter in the slot search only 86 (2884 B). Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this
// function's own symbol count.
// M3 lane 11 r227 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 82). The players iterator's table pointer is a scratch temporary outside the colouring list, so
// its ECX is the rotation step recorded above. Forms: both player searches comparing `players.datum_index ==` the
// table entry 84 (the compares swap their operands); `threshold` computed first in the loop body 371; `unit_index`
// read before the player test, the test on the local, 84 (EDI/EBP swap at the slot product); the slot-mismatch
// `continue` after the unit lookup 603 (+0x2); the vehicle-type test as `==` arms wrapping the loop with the reset in
// its `else` 82 (same code). Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this function's own symbol
// count.
// M3 lane 7 r293 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH each
// run; control 82). Forms on this body: the view's strength read once into a named local inside a view test 395; the
// two close counts added as `+= close` and `+= very_close` 608 (2894 B). Round 284's lead (held as a patch) re-applied
// without its positive-arm part, which this body already has: 18 (aligned 27, register-masked 0: only the head's `[eax
// + ecx + 0x58]` and the dot rows' component order left); without the `inline` on 0x1c8180 635 (2847 B); with 108
// unused initialised locals at the top a byte MATCH (2880 B), as round 284 found: the head row follows the function's
// symbol count. Not kept: the locals and the forward vector's zero initialiser are dead stores, and the `inline` is
// match-only. Body unchanged; still BLOCKED-BY 0x1c8180's file flags and about four 64-symbol chunks of real source.
// M3 lane 13 r223 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 82). Forms: the game time read into a named local ahead of the greeting test 82 (same code); the
// `close` test as one `if (near || (shared target ...)) close = true;` 556; an unused value read from the object and
// the other actor at the top of the type-2 arm (diagnostic, removed at once) 82 (same code: a value nothing reads
// adds nothing to the count the head row follows); the facing dot written `dot3f(&forward, &direction)` 82 (same
// code); 0x26be00's two parameters swapped in its definition, its eight declarations and its thirteen calls 82
// (same code here, and 0x26be00 still matches: the expanded helper's parameter order does not reach the head's
// address sort). Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this function's own symbol count.
// M3 lane 2 r222 (fast screens with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all
// MATCH each run; control 82, register-masked 7 rows). Forms: the greeting's two waits set in the arms of the settings
// test 518 (2862 B); the greeting's AI-player slot (+0x310) read once into a named `short` for the range test and both
// table indexes 514 (2846 B), as a `long` 549 (2831 B); the first search's counter as `short` 369; the players
// iterator and its loop in a block of their own 82 (same code). Reading: the earlier rounds' `inline` on 0x1c8180
// keeps every other caller a call, as retail does, so retail's 0x1c8180 most likely carried that keyword in its /Ob1
// file; the keyword stays match-only here. Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this function's
// own symbol count.
// M3 lane 15 r220 (H2M_FAST with 0x26be00, 0x26be30, 0x25d690, 0x25d740, 0x25d810, 0x1c8180 and 0x1c8150, all MATCH
// each run; control 82). Round 179's lead rebuilt on this body (the `__forceinline` object_get_forward and
// ai_player_index_get declarations, the vehicle type read three times, both player searches through ai_player_get and
// ai_player_index_get, the forward vector's zero initialiser, `inline` on 0x1c8180) 18; without the zero initialiser
// 17 (the same head row and 16 dot rows, so that dead store is not needed). Forms on the 17 lead: a range-checked
// short value from the object and the other actor in the type-2 arm, kept alive by an `__assume` (diagnostic, removed
// at once) 36 (first +0x13: the opening schedule moves too); the other-actor lookup tested `!= NONE` 25;
// `prop->unknown23` from the first lookup 652 (2848 B: retail looks the prop up twice); `close` and `very_close` in one
// declaration 17 (same code). Body unchanged; still BLOCKED-BY 0x1c8180's file flags and this function's own symbol
// count.
// @retail 0x266640
void function_266640(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long strongest_node = NONE, best_node = NONE;
	byte *data = (byte *)actor;
	short best_level = 0;
	real strongest = 0.0f;
	memset(data + 0x324, 0, 0x10);
	s_iterator iterator;
	function_26be00(actor_index, &iterator);
	s_node_view *entry;
	while ((entry = function_26be30(&iterator)) != NULL)
	{
		s_prop_datum *node = (s_prop_datum *)entry;
		long index = iterator.index;
		s_type_f95cd3 *view = function_25d740((s_prop_node *)node);
		s_type_5cfb45 *state = function_25d690(node);
		s_type_76cf92 *prop = prop_get(node->prop_index);
		if (node->state >= 1)
		{
			if (!view) continue;
			if (!function_25d690(node)->unknown5e)
			{
				short level = function_267180(node);
				if (level > best_level)
				{
					best_level = level;
					best_node = index;
				}
				if (prop_get(node->prop_index)->unknown23)
				{
					function_2672e0(view, (s_prop_node_view *)node);
					function_267700(actor_index, node, prop, view);
					if (node->unknown27 >= 1) ++*(char *)(data + 0x325);
					++*(char *)(data + 0x324);
				}
				else if (node->type == 2)
				{
					s_slot_object_view *object = object_get(node->object_index);
					s_actor_view *other = object->actor_index == NONE ? NULL : actor_get(object->actor_index);
					bool close = false;
					bool very_close = false;
					if (node->unknown28 < 8.0f) close = true;
					else if (*(bool *)((byte *)state + 0x62) && other &&
						*(long *)(data + 0x338) != NONE && *(long *)((byte *)other + 0x338) != NONE &&
						prop_ref_get(*(long *)(data + 0x338))->object_index == prop_ref_get(*(long *)((byte *)other + 0x338))->object_index)
						close = true;
					if (view->unknown06 == 0 || view->unknown06 == 1)
						very_close = node->unknown28 < 3.0f;
					if (close) ++*(char *)(data + 0x326);
					if (very_close) ++*(char *)(data + 0x327);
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
	if (strongest_node != *(long *)(data + 0x338)) function_267770(strongest_node, actor_index);
	function_266540(actor_index);
	*(bool *)(data + 0x340) = false;
	function_2662f0(actor_index);
	if (*(bool *)(data + 0x30c) && *(short *)(data + 0x310) >= 0 &&
		*(short *)(data + 0x310) < 2 && actor->unknown086 < 8)
	{
		s_ai_player *player = &g_4f55cc[*(short *)(data + 0x310)];
		if (player->unknown0c <= 0 || function_146650() - player->unknown0c > g_510c54->field_2_3 * 3)
		{
			short first = g_510c54->field_2_3 * 3;
			short second = g_510c54->field_2_3 * 15;
			real *settings = (real *)function_1e4a90(*(long *)(data + 0x54));
			if (settings)
			{
				first = (short)function_1469f0(settings[0]);
				second = (short)function_1469f0(settings[1]);
			}
			short elapsed = ++*(short *)(data + 0x30e);
			if (elapsed == first)
			{
				if (player->player_index != NONE)
					function_1fb7e0(0xa8, actor_index, NULL, *(long *)(g_4e8c24->data + (g_4f55cc[*(short *)(data + 0x310)].player_index & 0xffff) * 0x21c + 0x2c), NONE);
			}
			else if (elapsed == second && player->player_index != NONE)
				function_1fb7e0(0xa9, actor_index, NULL, *(long *)(g_4e8c24->data + (g_4f55cc[*(short *)(data + 0x310)].player_index & 0xffff) * 0x21c + 0x2c), NONE);
		}
		else *(short *)(data + 0x30e) = 0;
	}
	else *(short *)(data + 0x30e) = 0;
	if (actor->unknown26c == NONE || actor->unknown018 == NONE ||
		(actor->unknown024 != 1 && team_is_enemy(actor->unknown024, 1)))
	{
		actor->unknown31e = 0;
		*(short *)(data + 0x320) = 0;
		actor->unknown31c = NONE;
		return;
	}
	s_slot_object_view *vehicle = object_get(actor->unknown26c);
	short vehicle_type = *(short *)(g_4e3b44[vehicle->tag_index & 0xffff].bytes + 0x1f0);
	if (vehicle_type != 0 && vehicle_type != 1 && vehicle_type != 4)
	{
		actor->unknown31e = 0;
		*(short *)(data + 0x320) = 0;
		actor->unknown31c = NONE;
		return;
	}
	s_data_datum_iterator players;
	players.data = g_4e8c24;
	players.index = NONE;
	players.datum_index = NONE;
	while (data_datum_iterator_next(&players))
	{
		short player_table_index = NONE;
		for (long p = 0; p < 2; ++p)
			if (g_4f55cc[p].player_index == players.datum_index) { player_table_index = p; break; }
		s_ai_player *player = NULL;
		if (player_table_index != NONE) player = &g_4f55cc[player_table_index];
		short player_slot = NONE;
		for (long i = 0; i < 2; i++)
			if (g_4f55cc[i].player_index == players.datum_index) { player_slot = (short)i; break; }
		real score = 0.0f;
		long threshold = round_tick_count((real)g_510c54->field_2_3 * 2.0f);
		if (player && *(long *)(players.datum + 0x2c) != NONE)
		{
			long unit_index = *(long *)(players.datum + 0x2c);
			if (actor->unknown31c != NONE && actor->unknown31c != player_slot) continue;
			s_slot_object_view *unit = object_get(unit_index);
			if (*(short *)((byte *)unit + 0x1fc) == NONE)
			{
				real approach = 0.0f, facing = 0.0f;
				vector3f forward;
				object_get_forward(unit_index, &forward);
				point3f point;
				function_b9dd0(unit_index, &point);
				vector3f direction;
				vector3d_from_points3d(&point, &actor->position, &direction);
				real distance = function_30bf0(&direction);
				bool established = actor->unknown31c == player_slot && actor->unknown31e > (short)threshold;
				bool retain = true;
				if (!(distance > 0.0f)) continue;
				bool visible = true;
				long reference = function_25d810(unit_index, actor_index, false);
				vector3f velocity = unit->velocity;
				vector3f relative;
				vector3d_from_points3d((point3f const *)&vehicle->velocity, (point3f const *)&unit->velocity, &relative);
				if (function_30bf0(&velocity) > 0.0f)
					approach = dot3f(&velocity, &direction);
				if (function_30bf0(&relative) > 0.0f)
				{
					real value = dot3f(&relative, &direction);
					if (value > approach) approach = value;
				}
				if (reference != NONE && prop_ref_get(reference)->unknown27 < 1)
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
				if (score > 0.0f)
				{
					if (actor->unknown31c != NONE && actor->unknown31c != player_slot) continue;
					if (actor->unknown31c == NONE) { actor->unknown31e = 0; *(short *)(data + 0x320) = 0; }
					else if (*(short *)(data + 0x320) > 0) *(short *)(data + 0x320) -= 2;
					actor->unknown31c = player_slot;
				}
				else
				{
					if (actor->unknown31c != player_slot) continue;
					++*(short *)(data + 0x320);
					if (approach < 0.0f) ++*(short *)(data + 0x320);
					if (*(short *)(data + 0x320) > round_tick_count((real)g_510c54->field_2_3 * 4.0f) || actor->unknown31e < (short)threshold) retain = false;
				}
				if (actor->unknown31c == player_slot)
				{
					++actor->unknown31e;
					if (facing > 0.8660253882408142f && distance < 2.5f) ++actor->unknown31e;
				}
				if (retain) continue;
			}
		}
		if (actor->unknown31c == player_slot)
		{
			actor->unknown31c = NONE;
			actor->unknown31e = 0;
			*(short *)(data + 0x320) = 0;
		}
	}
}

struct s_actor_object_sample;
bool function_28fa60(long perception_index, point3f const *point, s_actor_object_sample *sample);

__declspec(noinline) bool __stdcall function_2641c0(long actor_index, s_2641c0 *sample, point3f const *point);

// @retail 0x2641c0
bool __stdcall function_2641c0(long actor_index, s_2641c0 *sample, point3f const *point)
{
    point3f const *const *point_reference = &point;
    s_actor_view *actor = actor_get(actor_index);
    if (*((byte *)actor + 7) && *(long *)((byte *)actor + 0x1c) != NONE)
        return function_28fa60(*(long *)((byte *)actor + 0x1c), *point_reference, (s_actor_object_sample *)sample);
    memcpy(sample, (byte *)actor + 0x22c, sizeof(*sample));
    return true;
}

// @retail 0x264210
void function_264210(long actor_index, long prop_ref_index)
{
    s_prop_datum *reference = (s_prop_datum *)(g_502418->data + (prop_ref_index & 0xffff) * 0x3c);
    s_2641c0 context;
    if (function_2641c0(actor_index, &context, &function_25d690(reference)->position))
        function_264330(actor_index, prop_ref_index, &context, 0, true);
}
