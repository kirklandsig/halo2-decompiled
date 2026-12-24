// @flags /O2 /Ob1 /arch:SSE /Gr
/* Decides where an actor points its weapon and where it looks. The requests that the actor's behaviors make
   are turned into directions within the limits of its character, and an actor without a request glances
   around. */

#include "base_definitions.h"
#include "data_array.h"
#include "real_math_types.h"
#include "globals.h"
#include "props.h"
#include "actor_shared_records.h"
#include "actor_path_movement.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"

/* The path an actor follows, as its record keeps it: the waypoints and the index of the current one. */
struct s_actor_look_path
{
	bool active;
	byte unknown01[0x2d - 1];
	char count;
	char index;
	byte unknown2f[0x3c - 0x2f];
	s_actor_path_point points[4];
};

typedef char assert_path_size[(sizeof(s_actor_look_path) == 0xac) ? 1 : -1];

/* The fields of an actor's record in g_actors that this file uses.
   aiming_mode: 0 along the movement, else idle; 1 idle; 2 to 4 as requested. Modes 3 and 4 also set the
   aim for moving, and mode 4 gives way only to an override of priority 1 or more.
   looking_mode: 0 and 1 along the aim or idle; 2 as requested. */
struct s_actor_looking_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool attention_enabled;
	byte unknown041[0x54 - 0x41];
	long character_definition_index;
	byte unknown058[0x84 - 0x58];
	short activity_state;
	short alert_state;
	byte unknown088[0x229 - 0x88];
	bool is_flying;
	byte unknown22a[2];
	point3f position;
	byte unknown238[0x264 - 0x238];
	bool direction_locked;
	byte unknown265;
	bool using_object;
	bool seated;
	byte unknown268[4];
	long object_index;
	short look_range_state;
	byte unknown272[0x27c - 0x272];
	s_location_view location;
	vector3f forward;
	byte unknown29c[0x328 - 0x29c];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long prop_index;
	long target_marker;
	bool target_marker_valid;
	byte unknown341[0x358 - 0x341];
	short attention_state;
	byte unknown35a[0x370 - 0x35a];
	point3f attention_point;
	byte unknown37c[0x41c - 0x37c];
	short aiming_mode;
	byte unknown41e[2];
	short aiming_direction_type;
	byte unknown422[2];
	long aiming_prop_index;
	byte unknown428[0x430 - 0x428];
	short looking_mode;
	byte unknown432[2];
	short looking_direction_type;
	byte unknown436[2];
	long looking_prop_index;
	byte unknown43c[0x48a - 0x43c];
	bool ignores_firing_direction;
	byte unknown48b[0x50c - 0x48b];
	union
	{
		s_actor_look_path route;
		struct
		{
			bool path_active;
			byte unknown50d[0x539 - 0x50d];
			char path_count;
			char path_index;
			byte unknown53b[0x548 - 0x53b];
			s_actor_path_point path[4];
		};
	};
	byte unknown5b8[0x5d0 - 0x5b8];
	bool movement_aiming;
	bool movement_aiming_valid;
	byte unknown5d2[0x5ec - 0x5d2];
	vector3f waypoint_delta;
	vector3f movement_aiming_direction;
	byte unknown604[0x684 - 0x604];
	short override_priority;
	short override_timer;
	short override_direction_type;
	byte unknown68a[2];
	vector3f override_target;
	long idle_aiming_timer;
	long idle_looking_timer;
	short idle_aiming_direction_type;
	byte unknown6a2[2];
	vector3f idle_aiming_direction;
	short idle_looking_direction_type;
	byte unknown6b2[2];
	vector3f idle_looking_direction;
	byte unknown6c0[0x6ce - 0x6c0];
	short animation_timer;
	byte unknown6d0;
	bool unrestricted_looking;
	bool attention_selected;
	byte unknown6d3;
	vector3f reference_vector;
	vector3f aiming_direction;
	vector3f looking_direction;
	bool aiming;
	byte unknown6f9[0x758 - 0x6f9];
	vector3f combat_direction;
	byte unknown764[0x80c - 0x764];
	short output_mode;
	byte unknown80e[2];
	dword output_flags;
	byte unknown814[0x828 - 0x814];
	vector3f output_reference;
	vector3f output_aiming;
	vector3f output_looking;
	point3f output_point;
	byte unknown858[0x888 - 0x858];
};

static inline s_actor_looking_view *actor_looking_get(long actor_index)
{
	return (s_actor_looking_view *)g_actors->data + (actor_index & 0xffff);
}

// Tells whether the actor aims at its current target, named either as the target or by its prop.
// @retail 0x298b60
bool actor_is_aiming_at_target(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming && actor->aiming_mode >= 2)
	{
		if (actor->aiming_direction_type == 2 ||
			(actor->aiming_direction_type == 1 && actor->aiming_prop_index == actor->prop_index))
			result = true;
	}
	return result;
}

// Mode 0 counts as looking at the target only at alert state 3 or higher and while aiming at it.
// Mode 1 never counts. Mode 2 checks the requested target or prop.
// @retail 0x298bc0
bool actor_is_looking_at_target(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->looking_mode == 0)
	{
		if (actor->alert_state >= 3)
			return actor_is_aiming_at_target(actor_index);
	}
	else if (actor->looking_mode == 2)
	{
		if (actor->looking_direction_type == 2 ||
			(actor->looking_direction_type == 1 && actor->looking_prop_index == actor->prop_index))
			result = true;
	}
	return result;
}

// Points the idle aim and look straight ahead and sets both idle timers to one second.
// @retail 0x297560
PRIVATE void actor_reset_idle_directions(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	real ticks = (real)g_game_time_globals->ticks_per_second;
	long rounded_ticks;
	/* Rounds to a whole tick in the current floating point rounding mode, as the original does. */
	__asm
	{
		fld ticks
		fistp rounded_ticks
	}
	actor->idle_aiming_timer = (short)rounded_ticks;
	actor->idle_looking_timer = (short)rounded_ticks;
	actor->idle_aiming_direction_type = 4;
	actor->idle_aiming_direction = actor->forward;
	actor->idle_looking_direction_type = 4;
	actor->idle_looking_direction = actor->forward;
}

// Decrements the idle aim and look timers without letting them fall below zero.
// @retail 0x297600
PRIVATE void actor_count_down_idle_look(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	/* The limit is applied to floating point values. Written this way to match the original's code. */
	real aiming = (real)(actor->idle_aiming_timer - 1);
	actor->idle_aiming_timer = (long)(aiming > 0.f ? aiming : 0.f);
	real looking = (real)(actor->idle_looking_timer - 1);
	actor->idle_looking_timer = (long)(looking > 0.f ? looking : 0.f);
}

real normalize2d(point2f *vector);

// Tells whether an aim lies within a cone around a reference direction. The cosine is that of the angle
// allowed between them. Without three_dimensional only the horizontal parts are compared.
// @retail 0x296d60
PRIVATE bool actor_direction_is_within_cone(real cosine, vector3f const *reference, vector3f const *aim, bool three_dimensional)
{
	bool result = false;
	if (three_dimensional)
	{
		result = reference->k * aim->k + reference->j * aim->j + reference->i * aim->i > cosine;
	}
	else
	{
		vector2f aim_horizontal = *(vector2f const *)aim;
		point2f reference_horizontal = *(point2f const *)reference;
		if (normalize2d_fast(&aim_horizontal) > 0.f &&
			normalize2d(&reference_horizontal) > 0.f)
		{
			real aim_y = aim_horizontal.j;
			if (reference_horizontal.x * aim_horizontal.i + reference_horizontal.y * aim_y > cosine)
				result = true;
		}
	}
	return result;
}

// Scores how much a prop draws the actor's attention. A body scores more in its first seven seconds. The
// first part of the score is dropped for the actor's own vehicle and for anyone in it, but also when both are
// on foot, since neither has a vehicle then.
// @retail 0x296600
PRIVATE real actor_score_prop_interest(long actor_index, long prop_ref_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	s_actor_object_observation *state = prop_state_get_from_ref(reference);
	s_prop_tracking_view *view = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	real interest = 0.f;
	if (reference->state >= 1 && reference->state <= 2)
	{
		if (state->has_depleted_body)
		{
			short ticks = *(short *)((byte *)state + 0x5c);
			interest = 7.f > (real)ticks * g_game_time_globals->rate ? 1.8f : 0.4f;
		}
		else
			interest = prop_get(reference->prop_index)->is_hostile ? 2.f : 1.f;
	}
	else if (prop_get(reference->prop_index)->is_hostile && reference->state >= 3)
		interest = 1.5f;
	if (reference->object_index == actor->object_index || state->vehicle_index == actor->object_index)
		interest = 0.f;
	real scale = state->vehicle_index == NONE ? 1.f : 1.5f;
	if (view)
	{
		switch (*(char *)((byte *)view + 0x3a))
		{
		case 1: interest += scale * 0.5f; break;
		case 2: interest += scale; break;
		case 3: interest += scale * 2.f; break;
		}
	}
	if (state->has_fired_recently)
		interest += scale * 2.f;
	if (view)
	{
		switch (*(char *)((byte *)view + 0x38))
		{
		case 1: return interest * 0.6f;
		case 3: return interest * 0.4f;
		case 4: break;
		default: return interest;
		}
	}
	return interest * 0.2f;
}

/* The looking settings of a character: angles in radians, times in seconds. */
struct s_actor_looking_properties
{
	real aiming_yaw;
	real aiming_pitch;
	real looking_yaw;
	real looking_pitch;
	real aiming_cosine;
	byte unknown14[4];
	real looking_cosine;
	byte unknown1c[4];
	real idle_aiming_angle;
	real idle_looking_angle;
	real moving_aiming_angle;
	real moving_looking_angle;
	real_bounds idle_time;
	real_bounds alternate_idle_time;
	real_bounds alert_idle_time;
	real_bounds alternate_alert_idle_time;
};

s_actor_looking_properties *character_looking_settings_get(long character_definition_index);

struct s_actor_looking_object
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x13c - 0xab];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short seat_index;
	byte unknown1fe[0x346 - 0x1fe];
	short animation_offset;
	byte unknown348[0x3dc - 0x348];
	byte movement_state;
};

struct s_actor_looking_object_header
{
	byte unknown00[8];
	s_actor_looking_object *object;
};

static inline s_actor_looking_object *actor_looking_object_get(long index)
{
	return ((s_actor_looking_object_header *)g_object_headers->data)[index & 0xffff].object;
}

struct s_actor_looking_seat
{
	byte unknown00[0x88];
	real minimum_yaw;
	real maximum_yaw;
	byte unknown90[0xb0 - 0x90];
};

struct s_actor_looking_unit_definition
{
	byte unknown00[0x1cc];
	s_actor_looking_seat *seats;
};

// Gets the cosines of the angles within which the actor may aim and look, or returns false when its character
// has no looking settings. An actor that uses a vehicle or sits in a seat has the aim limit of that vehicle
// or seat. Activity state 4, which the combat behavior sets, selects the moving angles.
// @retail 0x2973f0
PRIVATE bool actor_get_look_limits(long actor_index, real *looking_cosine, real *aiming_cosine, real *idle_aiming_cosine, real *idle_looking_cosine)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_definition_index);
	if (properties)
	{
		*aiming_cosine = properties->aiming_cosine;
		result = true;
		if (actor->using_object)
		{
			s_actor_looking_object *object = actor_looking_object_get(actor->object_index);
			s_tag_element *element = actor_get_character_vehicle_entry(actor_index, object->definition_index);
			if (element)
				*aiming_cosine = (real)cos(*(real *)((byte *)element + 0x70));
		}
		else if (actor->seated)
		{
			s_actor_looking_object *unit = actor_looking_object_get(actor->unit_index);
			if (unit->seat_index != NONE)
			{
				s_actor_looking_object *parent = actor_looking_object_get(unit->parent_index);
				s_actor_looking_unit_definition *definition = (s_actor_looking_unit_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
				s_actor_looking_seat *seat = &definition->seats[unit->seat_index];
				real yaw = 0.f - seat->minimum_yaw;
				*aiming_cosine = (real)cos(yaw > seat->maximum_yaw ? yaw : seat->maximum_yaw);
			}
		}
		*looking_cosine = properties->looking_cosine;
		if (actor->activity_state == 4)
		{
			*idle_aiming_cosine = (real)cos(properties->moving_aiming_angle);
			*idle_looking_cosine = (real)cos(properties->moving_looking_angle);
		}
		else
		{
			*idle_aiming_cosine = (real)cos(properties->idle_aiming_angle);
			*idle_looking_cosine = (real)cos(properties->idle_looking_angle);
		}
	}
	return result;
}

// Draws the time in ticks for which an idle direction is held. The character has separate ranges for actors
// at alert state 2 or more; extended makes the time half as long again. Without settings it is three seconds.
// @retail 0x297c10
PRIVATE long actor_choose_idle_look_duration(long actor_index, bool alternate_range, bool extended)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long result = g_game_time_globals->ticks_per_second * 3;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_definition_index);
	if (properties)
	{
		real lower, upper;
		if (actor->alert_state >= 2)
		{
			if (alternate_range)
			{
				lower = properties->alternate_alert_idle_time.lo;
				upper = properties->alternate_alert_idle_time.hi;
			}
			else
			{
				lower = properties->alert_idle_time.lo;
				upper = properties->alert_idle_time.hi;
			}
		}
		else if (alternate_range)
		{
			lower = properties->alternate_idle_time.lo;
			upper = properties->alternate_idle_time.hi;
		}
		else
		{
			lower = properties->idle_time.lo;
			upper = properties->idle_time.hi;
		}
		if (extended)
		{
			lower *= 1.5f;
			upper *= 1.5f;
		}
		/* The product is rounded to a whole tick only at the end. Written this way to match the original's
		   code. */
		real random = (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f);
		real ticks = (lower + (upper - lower) * random) * g_game_time_globals->ticks_per_second;
		long rounded;
		__asm
		{
			fld ticks
			fistp rounded
		}
		result = rounded;
	}
	return result;
}

// Tells whether the actor is free to glance around: not while its direction is locked, while a biped is in
// movement state 5, while it aims along its movement at activity state 4 or more, or while an animation
// blocks new actions.
// @retail 0x2982f0
PRIVATE bool actor_can_choose_idle_direction(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	if (actor->direction_locked)
		result = false;
	else
	{
		s_actor_looking_object *unit = actor_looking_object_get(actor->unit_index);
		if (unit->type == 0 && unit->movement_state == 5)
			result = false;
		else if (actor->activity_state >= 4 && actor->movement_aiming)
			result = false;
		else if (unit_animation_blocks_new_action(actor->unit_index))
			result = false;
	}
	return result;
}

static inline real actor_looking_normalize3d(vector3f *vector)
{
	real magnitude = magnitude3d(vector);
	if (!(fabs(magnitude) < 0.0001f))
	{
		vector3f_scale(vector, 1.f / magnitude, vector);
		return magnitude;
	}
	return 0.f;
}

void vector3d_apply_axis_rotation(vector3f *v, vector3f const *axis, real sine, real cosine);

/* Holds the result of a collision trace; the fraction of the ray before the hit is at +4 of it. */
struct s_collision_trace_buffer
{
	s_collision_test_result result;
};

// Tries up to ten random directions within the yaw and pitch bounds. Takes the first clear 3-unit ray
// or the one with the longest positive clear stretch. If none advances, or collision testing is off,
// all ten are drawn and the function returns false without writing a direction.
// @retail 0x296e60
PRIVATE bool actor_sample_clear_direction(point3f const *origin, vector3f const *forward, bool test_collision,
	real yaw_lower, real yaw_upper, real pitch_lower, real pitch_upper, vector3f *direction)
{
	bool result = false;
	vector3f best_direction = *g_real_math_forward3d;
	real best_fraction = 0.f;
	bool clear;
	vector3f pitch_axis;
	vector3f_assign(&pitch_axis, -forward->j, forward->i, 0.f);
	if (actor_looking_normalize3d(&pitch_axis) == 0.f)
		pitch_axis = *g_real_math_left3d;
	for (short attempt = 0; attempt < 10; ++attempt)
	{
		clear = true;
		dword *seed = &g_random_seeds->deterministic_seed;
		real yaw = random_real_between(seed, __FILE__, __LINE__, yaw_lower, yaw_upper);
		real pitch = random_real_between(seed, __FILE__, __LINE__, pitch_lower, pitch_upper);
		vector3f candidate = *forward;
		vector3d_apply_axis_rotation(&candidate, &pitch_axis, (real)sin(pitch), (real)cos(pitch));
		vector3d_apply_axis_rotation(&candidate, g_real_math_up3d, (real)sin(yaw), (real)cos(yaw));
		if (test_collision)
		{
			s_collision_trace_buffer collision;
			collision.result.surface_type_index = NONE;
			vector3f ray;
			vector3f_scale(&candidate, 3.f, &ray);
			clear = !collision_trace_line(0x10800001, origin, &ray, NONE, NONE, &collision.result);
			if (clear)
			{
				actor_looking_normalize3d(&candidate);
				*direction = candidate;
				result = true;
				break;
			}
			real fraction = *(real *)((byte *)&collision.result + 4);
			if (fraction > best_fraction)
			{
				best_fraction = fraction;
				best_direction = candidate;
			}
		}
	}
	if (!clear && best_fraction > 0.f)
	{
		actor_looking_normalize3d(&best_direction);
		*direction = best_direction;
		result = true;
	}
	return result;
}

/* What to aim or look at, as a type and its value: 0 along the movement, 1 a prop (index), 2 the actor's
   target, 3 a point, 4 a direction (vector), 5 the actor's attention point, 6 an object (index). */
struct s_actor_direction_specification
{
	short type;
	short padding;
	union
	{
		long index;
		point3f point;
		vector3f vector;
	};
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_root(long object_index);
void unit_get_eye_position(long unit_index, point3f *position);
void ai_object_get_position(long object_index, point3f *position);
long actor_find_active_weapon(long actor_index);
real vector3f_normalize_get_length(vector3f *v);

void unit_locate_head(long unit_index, point3f *position);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position);
void actor_get_aim_origin(long actor_index, point3f *position);
bool actor_aim_weapon_barrel(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3);
bool __stdcall actor_select_target_marker(long actor_index, long object_index);

// Turns a request into a unit vector and, when wanted, gives the target point. An aim is solved for the
// barrel of the active weapon; a look goes to the eyes or head of a unit. A target out of sight is taken at
// its last known position. False means no direction.
// @retail 0x2967b0
PRIVATE bool actor_resolve_direction(long actor_index, s_actor_direction_specification *specification,
	bool aiming, vector3f *direction, bool *has_target_point, point3f *aim_position)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result;
	bool point_valid;
	point_valid = result = false;
	point3f point;
	s_prop_datum *reference;
	s_actor_object_observation *state;
	long weapon_index;
	point3f origin;

	switch (specification->type)
	{
	case 0:
	{
		if (!actor->movement_aiming)
			goto done;
		*direction = actor->waypoint_delta;
		/* On foot in activity state 4, aim along the next leg within one unit of the waypoint. */
		if (actor_is_following_path(actor_index) && actor->object_index == NONE &&
			actor->activity_state == 4 && actor->route.index < actor->route.count - 1 &&
			magnitude3d(&actor->waypoint_delta) < 1.f)
		{
			s_actor_look_path const *route = &actor->route;
			path_point_vector_between(&route->points[route->index].node,
				&route->points[route->index + 1].node, direction);
		}
		goto normalize_direction;
	}

	case 2:
		if (actor->prop_index == NONE)
			goto done;
		reference = prop_ref_get(actor->prop_index);
		state = prop_state_get_from_ref(reference);
		point_valid = true;
		if (reference->state >= 1 && reference->state <= 2)
		{
			if (aiming)
			{
				long object_index = object_get_root(reference->object_index);
				if (!actor->target_marker_valid)
				{
					actor_select_target_marker(actor_index, object_index);
					actor->target_marker_valid = true;
				}
				s_object_marker marker;
				if (actor->target_marker && object_find_markers(object_index, actor->target_marker, &marker, 1, false))
					point = marker.matrix.position;
				else
					point = *(point3f *)((byte *)state + 0x10);
				goto aim_at_point;
			}
			long object_index = reference->object_index;
			s_actor_looking_object *object = actor_looking_object_get(object_index);
			if (((1 << object->type) & 3) && object->player_index != NONE)
				unit_get_eye_position(object_index, &point);
			else
				point = *(point3f *)((byte *)state + 0x30);
			goto aim_at_point;
		}
		else if (state->sample_ticks != NONE)
		{
			path_point_get_world_position((s_path_node_position const *)&state->path_point, &point);
			if (!aiming)
				actor_predict_aim_origin(reference->object_index, 1, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case 1:
		reference = (s_prop_datum *)record_pool_lookup(g_prop_references, specification->index);
		if (!reference)
			goto done;
		state = prop_state_get_from_ref(reference);
		point_valid = true;
		if (reference->state >= 1 && reference->state <= 2)
		{
			long object_index = reference->object_index;
			s_actor_looking_object *object = actor_looking_object_get(object_index);
			if (((1 << object->type) & 3) && !aiming)
			{
				if (object->player_index != NONE)
					unit_get_eye_position(object_index, &point);
				else
					unit_locate_head(object_index, &point);
			}
			else
				ai_object_get_position(object_index, &point);
			goto aim_at_point;
		}
		else if (reference->state >= 1 && state->sample_ticks != NONE)
		{
			path_point_get_world_position((s_path_node_position const *)&state->path_point, &point);
			if (!aiming)
				actor_predict_aim_origin(reference->object_index, 1, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case 3:
		point = specification->point;
		point_valid = true;
		goto aim_at_point;

	case 4:
		*direction = specification->vector;
		goto normalize_direction;

	case 5:
		if (actor->attention_state <= 0)
			goto done;
		point = actor->attention_point;
		point_valid = true;
		goto aim_at_point;

	case 6:
		{
			long object_index = specification->index;
			if (object_index == actor->unit_index)
				goto done;
			s_actor_looking_object *object = (s_actor_looking_object *)object_try_get(object_index, 0xffffffff);
			if (!object)
				goto done;
			if (((1 << object->type) & 3) && !aiming)
			{
				if (object->player_index != NONE)
					unit_get_eye_position(object_index, &point);
				else
					unit_locate_head(object_index, &point);
			}
			else
				ai_object_get_position(object_index, &point);
			point_valid = true;
			goto aim_at_point;
		}
	default:
		goto done;
	}

aim_at_point:
	if (aiming)
	{
		weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			actor_get_aim_origin(actor_index, &origin);
			// The volatile read is written this way to match the original's code.
			result = actor_aim_weapon_barrel(*(long const volatile *)&actor_index, weapon_index, 0, &origin, &point, false, direction,
				NULL, NULL, NULL, NULL);
			if (!result)
			{
				vector3d_from_points3d(&origin, &point, direction);
				result = vector3f_normalize_get_length(direction) > 0.f;
				if (!result)
					goto done;
			}
			goto output_point;
		}
	}
	vector3d_from_points3d(&actor->position, &point, direction);
normalize_direction:
	result = vector3f_normalize_get_length(direction) > 0.f;
	if (!result)
		goto done;
	if (!point_valid)
		goto done;
output_point:
	if (has_target_point && aim_position)
	{
		*has_target_point = true;
		*aim_position = point;
	}
done:
	return result;
}

// Sets the aim that the actor keeps while it moves, in aiming modes 3 and 4. An aim along the movement ends
// with the path.
// @retail 0x296580
void actor_update_movement_aim(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming_direction_type == 0 && !actor_looking_get(actor_index)->path_active)
	{
		actor->aiming_mode = 0;
		return;
	}
	if (actor->aiming_mode >= 3 &&
		actor_resolve_direction(actor_index, (s_actor_direction_specification *)&actor->aiming_direction_type,
			true, &actor->movement_aiming_direction, NULL, NULL))
		actor->movement_aiming_valid = true;
	else
		actor->movement_aiming_valid = false;
}

real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);
real arccosine_clamped(real cosine);

// Allows yaw and pitch to exceed the character's limits by up to 0.01 radians. Skips the test when
// unrestricted_looking is set, settings or a direction are missing, or either horizontal vector vanishes.
// @retail 0x297a50
PRIVATE bool actor_is_within_look_limits(long actor_index, bool aiming, s_actor_direction_specification *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_definition_index);
	if (actor->unrestricted_looking)
		return result;
	vector3f direction;
	if (properties && actor_resolve_direction(actor_index, specification, aiming, &direction, NULL, NULL))
	{
		vector3f forward = actor->forward;
		forward.k = 0.f;
		vector3f horizontal = direction;
		horizontal.k = 0.f;
		if (vector3f_normalize_get_length(&horizontal) != 0.f && vector3f_normalize_get_length(&forward) != 0.f)
		{
			real cosine = dot3f(&horizontal, &direction);
			cosine = cosine < -1.f ? -1.f : (cosine > 1.f ? 1.f : cosine);
			real pitch = arccosine_clamped(cosine);
			if (direction.k < 0.f)
				pitch = 0.f - pitch;
			real yaw = vector2f_signed_angle_between((vector2f *)&forward, (vector2f *)&horizontal);
			if (aiming)
			{
				if (fabs(yaw) > properties->aiming_yaw + 0.01 || fabs(pitch) > properties->aiming_pitch + 0.01)
					result = false;
			}
			else if (fabs(yaw) > properties->looking_yaw + 0.01 || fabs(pitch) > properties->looking_pitch + 0.01)
				result = false;
		}
	}
	return result;
}

/* 10, 10 and 5 degrees in radians. They are set at start-up, as in the original. */
real g_actor_idle_look_pitch_limit, g_actor_idle_look_yaw_range, g_actor_idle_look_pitch_range;
static bool const initialize_actor_look_limits =
	(g_actor_idle_look_pitch_limit = 0.17453292f,
	 g_actor_idle_look_yaw_range = 0.17453292f,
	 g_actor_idle_look_pitch_range = 0.08726646f, true);

// Samples around the facing, current aim or idle aim. A look_range_state above 1 scales the character
// limits and the bounds around the idle aim to 60 percent. The range around the current aim is unchanged.
// A partly clear ray can suffice. On failure the actor faces forward and the function returns false.
// @retail 0x297660
PRIVATE bool actor_choose_idle_direction(long actor_index, bool use_aiming_direction, bool use_character_bounds,
	s_actor_direction_specification *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	real yaw_lower = 0.f, yaw_upper = 0.f, pitch_lower = 0.f, pitch_upper = 0.f;
	real scale = 1.f;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_definition_index);
	if (properties)
	{
		vector3f base;
		if (actor->look_range_state > 1)
			scale = 0.6f;
		if (use_character_bounds)
		{
			base = actor->forward;
			base.k = 0.f;
			if (vector3f_normalize_get_length(&base) == 0.f)
				base = *g_real_math_forward3d;
			real yaw = properties->aiming_yaw * scale;
			yaw_upper = yaw;
			yaw_lower = 0.f - yaw;
			real minimum = 0.f - g_actor_idle_look_pitch_limit;
			real pitch = properties->aiming_pitch * scale;
			real lower = 0.f - pitch;
			pitch_lower = minimum > lower ? minimum : lower;
			pitch_upper = g_actor_idle_look_pitch_limit > pitch ? pitch : g_actor_idle_look_pitch_limit;
		}
		else
		{
			if (use_aiming_direction)
				base = actor->aiming_direction;
			else if (!actor_resolve_direction(actor_index,
				(s_actor_direction_specification *)&actor->idle_aiming_direction_type, false, &base, NULL, NULL))
				base = actor->forward;
			vector3f horizontal = base;
			horizontal.k = 0.f;
			if (vector3f_normalize_get_length(&horizontal) != 0.f)
			{
				vector3f aiming_horizontal = actor->aiming_direction;
				aiming_horizontal.k = 0.f;
				if (vector3f_normalize_get_length(&aiming_horizontal) != 0.f)
				{
					real *angles = actor->activity_state == 4 ? &properties->moving_aiming_angle : &properties->idle_aiming_angle;
					if (use_aiming_direction)
					{
						yaw_lower = 0.f - angles[0];
						yaw_upper = angles[1];
						pitch_lower = -0.17453292f;
						pitch_upper = 0.17453292f;
					}
					else
					{
						real yaw = vector2f_signed_angle_between((vector2f *)&aiming_horizontal, (vector2f *)&horizontal);
						real cosine = dot3f(&horizontal, &base);
						cosine = cosine < -1.f ? -1.f : (cosine > 1.f ? 1.f : cosine);
						real pitch = arccosine_clamped(cosine);
						if (base.k < 0.f)
							pitch = 0.f - pitch;
						real yaw_minimum = yaw - g_actor_idle_look_yaw_range;
						real yaw_maximum = yaw + g_actor_idle_look_yaw_range;
						real pitch_minimum = pitch - g_actor_idle_look_pitch_range;
						real pitch_maximum = pitch + g_actor_idle_look_pitch_range;
						real yaw_limit = angles[0] * scale;
						real negative_yaw_limit = 0.f - yaw_limit;
						if (!(yaw_minimum > negative_yaw_limit))
							yaw_minimum = negative_yaw_limit;
						if (yaw_maximum > yaw_limit)
							yaw_maximum = yaw_limit;
						real pitch_lower_limit = scale * -0.17453292f;
						if (!(pitch_minimum > pitch_lower_limit))
							pitch_minimum = pitch_lower_limit;
						real pitch_upper_limit = scale * 0.17453292f;
						if (pitch_maximum > pitch_upper_limit)
							pitch_maximum = pitch_upper_limit;
						yaw_lower = yaw_minimum - yaw;
						yaw_upper = yaw_maximum - yaw;
						pitch_lower = pitch_minimum - pitch;
						pitch_upper = pitch_maximum - pitch;
					}
				}
			}
		}
		specification->type = 4;
		result = actor_sample_clear_direction(&actor->position, &base, true,
			yaw_lower, yaw_upper, pitch_lower, pitch_upper, &specification->vector);
	}
	if (!result)
	{
		specification->type = 4;
		specification->vector = actor->forward;
	}
	return result;
}

struct s_actor_looking_structure_view
{
	byte unknown000[0xc4];
	long pathfinding_count;
	s_pathfinding_data *pathfinding;
};

// When the way ahead is blocked within 1.25 units, finds the most open of eight directions, traced up to 5
// units, with a preference for those near the facing. It gives a direction only when the best one is more
// than about 45 degrees off the facing. Written this way to match the original's code.
// @retail 0x297d30
PRIVATE bool actor_find_open_direction(long actor_index, s_actor_direction_specification *specification)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_actor_looking_structure_view *structure = (s_actor_looking_structure_view *)g_loaded_level_section;
	s_pathfinding_data *pathfinding = NULL;
	if (structure->pathfinding_count > 0)
		pathfinding = structure->pathfinding;
	if (actor->object_index == NONE && !actor->is_flying && !actor->direction_locked)
	{
		actor_update_path_location(actor_index);
		if (actor->location.sector_index != NONE)
		{
			vector3f const *facing = &actor->forward;
			vector3f forward = *facing;
			forward.k = 0.f;
			real length = vector3f_normalize_get_length(&forward);
			if (length > 0.f)
			{
				path_node_vector_from_world(actor->location.point.output_index, &forward, &forward);
				point3f const *origin = &actor->location.point.point;
				s_path_trace_result trace;
				path_trace_sectors(actor->location.sector_index, NULL, &trace, pathfinding,
					origin, NONE, &forward, 1.25f, 0);
				/* The first byte of the result tells whether the trace was blocked; the return value is not
				   used. */
				bool blocked = *(byte *)&trace.blocked != 0;
				if (blocked)
				{
					long const direction_count = 8;
					vector3f directions[direction_count];
					short best_index = NONE;
					real best_score = 0.f;
					for (short i = 0; i < direction_count; ++i)
					{
						directions[i] = *facing;
						real fraction = 1.f;
						real angle = (real)i * 0.785398185f;
						vector3d_apply_axis_rotation(&directions[i], g_real_math_up3d, (real)sin(angle), (real)cos(angle));
						path_trace_sectors(actor->location.sector_index, NULL, &trace, pathfinding,
							origin, NONE, &directions[i], 5.f, 0);
						blocked = *(byte *)&trace.blocked != 0;
						if (blocked)
						{
							real distance = trace.distance;
							fraction = distance * 0.2f;
						}
						real score = dot3f(&directions[i], &forward);
						score = (0.6f > score ? 0.6f : score) * fraction;
						if (score > best_score)
						{
							best_score = score;
							best_index = i;
						}
					}
					if (best_index != NONE)
					{
						if (0.7f > dot3f(&directions[best_index], &forward))
						{
							path_node_vector_to_world(actor->location.point.output_index, &directions[best_index], &directions[best_index]);
							specification->type = 4;
							specification->vector = directions[best_index];
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}

// Renews the idle aim and look when their timers run out or they leave the look limits, and gives the
// direction of the one asked for, or the actor's forward vector when it has none. Always returns true.
// @retail 0x2980d0
PRIVATE bool actor_update_idle_direction(long actor_index, bool looking, bool use_character_bounds, vector3f *direction)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (use_character_bounds && actor->unrestricted_looking && actor->attention_enabled &&
		actor_find_open_direction(actor_index, ((s_actor_direction_specification *)&actor->idle_aiming_direction_type)))
	{
		actor->idle_aiming_timer = actor_choose_idle_look_duration(actor_index, use_character_bounds, true);
		actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_character_bounds, false);
		*((s_actor_direction_specification *)&actor->idle_looking_direction_type) = *((s_actor_direction_specification *)&actor->idle_aiming_direction_type);
		actor->attention_selected = true;
	}
	else
	{
		if (actor->idle_aiming_timer == 0 || !actor_is_within_look_limits(actor_index, use_character_bounds, ((s_actor_direction_specification *)&actor->idle_aiming_direction_type)))
		{
			if (use_character_bounds && (random_next(&g_random_seeds->deterministic_seed) & 0x8000) > 0 &&
				actor->idle_looking_timer > g_game_time_globals->ticks_per_second &&
				actor_is_within_look_limits(actor_index, use_character_bounds, ((s_actor_direction_specification *)&actor->idle_looking_direction_type)))
				*((s_actor_direction_specification *)&actor->idle_aiming_direction_type) = *((s_actor_direction_specification *)&actor->idle_looking_direction_type);
			else
				actor_choose_idle_direction(actor_index, true, use_character_bounds, ((s_actor_direction_specification *)&actor->idle_aiming_direction_type));
			actor->idle_aiming_timer = actor_choose_idle_look_duration(actor_index, use_character_bounds, true);
			actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_character_bounds, false);
			*((s_actor_direction_specification *)&actor->idle_looking_direction_type) = *((s_actor_direction_specification *)&actor->idle_aiming_direction_type);
		}
		if (looking && (actor->idle_looking_timer == 0 ||
			!actor_is_within_look_limits(actor_index, use_character_bounds, ((s_actor_direction_specification *)&actor->idle_looking_direction_type))))
		{
			actor_choose_idle_direction(actor_index, false, use_character_bounds, ((s_actor_direction_specification *)&actor->idle_looking_direction_type));
			actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_character_bounds, false);
		}
	}
	bool decoded;
	if (looking)
		decoded = actor_resolve_direction(actor_index, ((s_actor_direction_specification *)&actor->idle_looking_direction_type), use_character_bounds, direction, NULL, NULL);
	else
		decoded = actor_resolve_direction(actor_index, ((s_actor_direction_specification *)&actor->idle_aiming_direction_type), use_character_bounds, direction, NULL, NULL);
	if (!decoded)
		*direction = actor->forward;
	return true;
}

bool actor_is_firing_at_target(long actor_index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
void unit_animation_channel_blend_set(long object_index, short channel, real value, real time);
point3f *object_get_world_position(long object_index, point3f *result);

/* The pose mode of a unit's actions (src/unit_actions.cpp): 5 perched, 6 in cover, 7 peeking from cover. It
   is a struct to match the original's code. */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);

/* The arguments of unit request 0x2d, which puts a unit in a perch pose at a point; the side is 0 or 1. */
struct s_actor_looking_turn_request
{
	long type;
	short side;
	byte unknown06[2];
	point3f position;
	vector3f forward;
};

// Chooses aim and gaze for the unit. Cover, firing, an eligible override and the aiming mode take
// precedence in that order. An out-of-cone aim normally falls back to reference_vector. While peeking,
// the actor keeps a requested aim in modes 2 to 4 and can ask to leave the pose instead.
// @retail 0x298370
void actor_update_looking(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long unit_index;
	bool idle = false;
	bool turning_in_place = false;
	bool has_target_point = false;
	s_unit_action_state action(unit_action_get_pose_mode(actor->unit_index).value);
	point3f aim_place;

	actor_count_down_idle_look(actor_index);
	actor->aiming_direction = actor->forward;
	actor->looking_direction = actor->forward;

	real looking_cosine, aiming_cosine;
	real idle_cosines[2];
	bool unrestricted = false;
	if (actor_get_look_limits(actor_index, &looking_cosine, &aiming_cosine, &idle_cosines[0], &idle_cosines[1]))
	{
		vector3f direction;
		bool found = false;

		if (action.value == 6)
		{
			s_object_marker marker;
			unit_index = actor->unit_index;
			if (object_find_markers(unit_index, 0x4000095, &marker, 1, false) > 0)
			{
				direction = marker.matrix.forward;
				direction.k = 0.f;
				found = vector3f_normalize_get_length(&direction) > 0.f;
				aiming_cosine = -1.f;
			}
		}
		else if (actor_is_firing_at_target(actor_index) && !actor->ignores_firing_direction)
		{
			direction = actor->combat_direction;
			found = vector3f_normalize_get_length(&direction) > 0.f;
		}
		else if (actor->activity_state < 4 && actor->override_timer > 0 &&
			(actor->aiming_mode < 4 || actor->override_priority >= 1))
		{
			if (actor_resolve_direction(actor_index, (s_actor_direction_specification *)&actor->override_direction_type,
				true, &direction, NULL, NULL))
			{
				found = true;
				unrestricted = true;
			}
		}
		else
		{
			switch (actor->aiming_mode)
			{
			case 0:
				if (actor->activity_state >= 4 && actor->movement_aiming)
				{
					s_actor_direction_specification movement;
					movement.type = 0;
					if (actor_resolve_direction(actor_index, &movement, true, &direction, NULL, NULL))
					{
						found = true;
						unrestricted = true;
					}
				}
				/* fall through */
			case 1:
				if (actor_can_choose_idle_direction(actor_index) && actor_update_idle_direction(actor_index, false, true, &direction))
				{
					found = true;
					idle = true;
				}
				break;
			case 2:
			case 3:
			case 4:
				if (actor_resolve_direction(actor_index, (s_actor_direction_specification *)&actor->aiming_direction_type,
					true, &direction, NULL, NULL))
				{
					found = true;
					if (action.value == 7)
					{
						turning_in_place = true;
						aiming_cosine = 0.707106769f;
					}
				}
				break;
			}
		}

		if (found && (actor->unrestricted_looking || unrestricted ||
			actor_direction_is_within_cone(aiming_cosine, &actor->forward, &direction, actor->is_flying)))
		{
			actor->aiming_direction = direction;
			actor->aiming = true;
		}
		else if (found && turning_in_place)
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
				unit_request_by_type(actor->unit_index, 0x27);
			actor->aiming_direction = direction;
			actor->aiming = true;
		}
		else
		{
			actor->aiming_direction = actor->reference_vector;
			actor->aiming = false;
		}

		vector3f looking;
		bool looked = false;
		if (action.value == 6)
		{
			looking = actor->aiming_direction;
			looked = true;
		}
		else if (actor->override_timer > 0 && (actor->aiming_mode < 4 || actor->override_priority >= 1))
		{
			if (actor_resolve_direction(actor_index, (s_actor_direction_specification *)&actor->override_direction_type,
				false, &direction, &has_target_point, &aim_place))
			{
				looking = direction;
				looked = true;
			}
		}
		else
		{
			switch (actor->looking_mode)
			{
			case 0:
			case 1:
				if (actor->aiming_mode >= 4 || actor->threat_level >= 4 ||
					(actor->activity_state >= 4 && actor->movement_aiming) ||
					!actor_can_choose_idle_direction(actor_index) || (idle && actor->alert_state >= 3))
				{
					looking = actor->aiming_direction;
					looked = true;
				}
				else if (actor_update_idle_direction(actor_index, true, false, &direction))
				{
					looking = direction;
					looked = true;
					idle = true;
				}
				break;
			case 2:
				if (actor_resolve_direction(actor_index, (s_actor_direction_specification *)&actor->looking_direction_type,
					false, &direction, &has_target_point, &aim_place))
				{
					looking = direction;
					looked = true;
				}
				break;
			}
		}
		if (looked)
			actor->looking_direction = looking;
		else
			actor->looking_direction = actor->forward;

		if (!idle)
			actor_reset_idle_directions(actor_index);
		if (actor->unrestricted_looking)
		{
			actor->reference_vector = actor->aiming_direction;
			actor->unrestricted_looking = false;
		}
	}

	if (!actor->is_flying)
	{
		actor->reference_vector.k = 0.f;
		if (vector3f_normalize_get_length(&actor->reference_vector) == 0.f)
			actor->reference_vector = actor->forward;
	}
	if (actor->override_timer > 0 && --actor->override_timer <= 0)
		actor->override_priority = 0;

	if (actor->aiming)
	{
		unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && !actor_is_following_path(actor_index) && action.value == 5)
		{
			long first, second;
			unit_index = actor->unit_index;
			if (unit_animation_get_current_names(unit_index, &first, &second))
			{
				bool current_side;
				switch (first)
				{
				case 0xf000545:
					current_side = true;
					break;
				case 0x10000546:
					current_side = false;
					break;
				default:
					goto turn_done;
				}
				/* Aiming over 20 degrees to the other side triggers a request to switch perch sides. */
				point2f aiming = *(point2f const *)&actor->aiming_direction;
				point2f forward = *(point2f const *)&actor->forward;
				if (normalize2d(&aiming) > 0.f && normalize2d(&forward) > 0.f)
				{
					real yaw = vector2f_signed_angle_between((vector2f *)&forward, (vector2f *)&aiming);
					bool desired_side = yaw > 0.f;
					if (desired_side != current_side && fabs(yaw) > 0.34906584f)
					{
						s_actor_looking_turn_request request;
						request.type = 0x2d;
						request.side = !desired_side;
						object_get_world_position(unit_index, &request.position);
						request.forward = actor->forward;
						unit_request_dispatch(unit_index, (s_unit_request *)&request);
					}
				}
			}
		}
	}
turn_done:
	if (actor->animation_timer > 0 && --actor->animation_timer <= 0)
		unit_animation_channel_blend_set(actor->unit_index, NONE, 1.f, 2.5f);

	actor->output_reference = actor->reference_vector;
	actor->output_aiming = actor->aiming_direction;
	actor->output_looking = actor->looking_direction;
	s_actor_looking_view *output = actor_looking_get(actor_index);
	if (actor->attention_selected)
		output->output_flags |= 8;
	else
		output->output_flags &= ~8;
	if (has_target_point)
	{
		actor->output_flags |= 0x8000;
		actor->output_point = aim_place;
	}
	actor->output_mode = actor->alert_state < 2;
}
