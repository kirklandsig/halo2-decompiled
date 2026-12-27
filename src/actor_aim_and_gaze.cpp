// @flags /O2 /Ob1 /arch:SSE /Gr
/* Decides where an actor points its weapon and where it looks. It resolves the requests that the actor's
   behaviors make, checks aim limits when they apply and can choose idle glances without a request.
   actor_update_looking brings the requests together near the end. actor_get_aim_origin finds the point
   the actor aims from. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "unit_requests.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "data_array.h"
#include "real_math_types.h"
#include "globals.h"
#include "props.h"
#include "actor_shared_records.h"
#include "actor_path_movement.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "layout_checks.h"
#include "actor_aim_and_gaze.h"
#include "actor_behavior.h"
#include "actor_datum.h"
#include "actor_movement.h"
#include "actor_path_maneuvers.h"
#include "actor_threat_assessment.h"
#include "unit_record.h"
#include "units.h"
#include "object_tag_definitions.h"
#include "path_node_bindings.h"
#include "view_projection_and_weather.h"
#include "character_tag_accessors.h"
#include "random_numbers.h"
#include "object_queries.h"
#include "unit_eye_position.h"
#include "ai.h"
#include "actor_unit_management.h"
#include "unit_object_type.h"
#include "actor_targeting.h"
#include "vector_angle_and_perpendicular.h"
#include "clamped_arccosine.h"
#include "unit_animation_control.h"
#include "ai_path_locations.h"
#include "actor_firing_patterns.h"
#include "unit_animation_layers.h"
#include "simulation_entity_create.h"
#include "unit_actions.h"
#include "collision_result.h"
#include "weapons.h"

enum
{
	_actor_aim_default = 0,
	_actor_aim_idle = 1,
	_actor_look_default = 0,
	_actor_look_idle = 1,
	_aim_origin_head = 1,
	k_first_weapon_barrel = 0,
	k_default_idle_seconds = 3,
	k_idle_direction_attempts = 10,
	k_idle_choice_bit_mask = 0x8000,
	k_precise_facing_flag = 8,
	k_look_point_flag = 0x8000
};

// Character angles and the corresponding cosine outputs are paired in this order.
enum
{
	_idle_aim = 0,
	_idle_look = 1,
	k_idle_direction_count = 2
};

#define k_recent_body_interest 1.8f
#define k_old_body_interest 0.4f
#define k_hostile_interest 2.f
#define k_nonhostile_interest 1.f
#define k_remembered_hostile_interest 1.5f
#define k_vehicle_interest_scale 1.5f
#define k_slow_motion_interest 0.5f
#define k_fast_motion_interest 2.f
#define k_recent_fire_interest 2.f
#define k_close_interest_scale 0.6f
#define k_far_interest_scale 0.4f
#define k_distant_interest_scale 0.2f
#define k_recent_body_seconds 7.f
#define k_extended_idle_time_scale 1.5f
#define k_idle_ray_length 3.f
#define k_next_leg_distance 1.f
#define k_look_limit_tolerance 0.01
#define k_idle_pitch_limit 0.17453292f
#define k_idle_yaw_range 0.17453292f
#define k_idle_pitch_range 0.08726646f
#define k_vehicle_steering_angle_scale 0.6f
#define k_blocked_ahead_distance 1.25f
#define k_open_direction_step 0.7853982f
#define k_open_direction_distance 5.f
#define k_inverse_open_direction_distance 0.2f
#define k_minimum_facing_weight 0.6f
#define k_open_direction_cosine 0.7f
#define k_peeking_aim_cosine 0.70710677f
#define k_perch_turn_angle 0.34906584f
#define k_dialogue_blend_time 2.5f

// Each path node starts twelve bytes into its path entry.
struct s_actor_look_path
{
	bool active;
	byte unknown01[0x2d - 1];
	char count;
	char index;
	byte unknown2f[0x3c - 0x2f];
	s_actor_path_point points[k_actor_path_step_count];
};

CHECK_SIZE(s_actor_look_path, 0xac);
CHECK_OFFSET(s_actor_look_path, points, 0x3c);

// This view keeps the path nodes together and the idle targets as whole vectors.
struct s_actor_looking_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool can_update_path;
	byte unknown041[0x54 - 0x41];
	long character_index;
	byte unknown058[0x84 - 0x58];
	short activity_mode;
	short alert_state;
	byte unknown088[0x229 - 0x88];
	bool is_flying;
	byte unknown22a[2];
	point3f head_position;
	byte unknown238[0x264 - 0x238];
	bool is_airborne;
	byte unknown265;
	bool is_driver;
	bool is_passenger;
	byte unknown268[4];
	long vehicle_index;
	short steering_mode;
	byte unknown272[0x27c - 0x272];
	s_location_view path_location;
	vector3f forward;
	byte unknown29c[0x328 - 0x29c];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long prop_ref_index;
	long target_marker;
	bool has_checked_target_marker;
	byte unknown341[0x358 - 0x341];
	short hazard_type;
	byte unknown35a[0x370 - 0x35a];
	point3f hazard_position;
	byte unknown37c[0x41c - 0x37c];
	short aiming_mode;
	byte unknown41e[2];
	short aiming_direction_type;
	byte unknown422[2];
	long aiming_prop_ref_index;
	byte unknown428[0x430 - 0x428];
	short looking_mode;
	byte unknown432[2];
	short looking_direction_type;
	byte unknown436[2];
	long looking_prop_ref_index;
	byte unknown43c[0x48a - 0x43c];
	bool ignores_firing_direction;
	byte unknown48b[0x50c - 0x48b];
	s_actor_look_path route;
	byte unknown5b8[0x5d0 - 0x5b8];
	bool is_moving;
	bool movement_aiming_valid;
	byte unknown5d2[0x5ec - 0x5d2];
	vector3f path_direction; // Vector to the waypoint or the direction supplied by a direct move.
	vector3f movement_aiming_direction;
	byte unknown604[0x684 - 0x604];
	short override_priority;
	short override_ticks;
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
	short dialogue_animation_ticks;
	byte unknown6d0;
	bool can_look_freely;
	bool requires_precise_facing;
	byte unknown6d3;
	vector3f reference_vector;
	vector3f aiming_direction;
	vector3f looking_direction;
	bool aiming;
	byte unknown6f9[0x758 - 0x6f9];
	vector3f combat_direction;
	byte unknown764[0x80c - 0x764];
	short output_aiming_mode;
	byte unknown80e[2];
	dword output_flags;
	byte unknown814[0x828 - 0x814];
	vector3f output_reference;
	vector3f output_aiming;
	vector3f output_looking;
	point3f output_point;
	byte unknown858[0x888 - 0x858];
};

CHECK_SIZE(s_actor_looking_view, sizeof(s_actor_view));
CHECK_OFFSET(s_actor_looking_view, route, 0x50c);
CHECK_OFFSET(s_actor_looking_view, idle_aiming_direction, 0x6a4);
CHECK_OFFSET(s_actor_looking_view, requires_precise_facing, offsetof(s_actor_view, requires_precise_facing));
CHECK_OFFSET(s_actor_looking_view, output_aiming_mode, offsetof(s_actor_view, output_aiming_mode));
CHECK_OFFSET(s_actor_looking_view, output_point, 0x84c);

// Returns the actor with its idle aim and gaze stored as whole vectors.
static inline s_actor_looking_view *actor_looking_get(long actor_index)
{
	return (s_actor_looking_view *)g_actors->data + (actor_index & k_record_pool_index_mask);
}

// Tells whether the actor is aiming and its aim request names the target or its prop.
// A prop represents an object or swarm known to the group. Neither test requires a current target.
// @retail 0x298b60
bool actor_is_aiming_at_target(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming && actor->aiming_mode >= _actor_aim_requested)
	{
		if (actor->aiming_direction_type == _actor_direction_target ||
			(actor->aiming_direction_type == _actor_direction_prop && actor->aiming_prop_ref_index == actor->prop_ref_index))
			result = true;
	}
	return result;
}

// Returns true if an explicit gaze request names the target or its prop, or if default gaze
// passes the aim test at k_alert_fast_notice or above. The aim test calls actor_is_aiming_at_target.
// Neither test requires a current target or checks the final gaze direction.
// @retail 0x298bc0
bool actor_is_looking_at_target(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->looking_mode == _actor_look_default)
	{
		if (actor->alert_state >= k_alert_fast_notice)
			return actor_is_aiming_at_target(actor_index);
	}
	else if (actor->looking_mode == _actor_look_requested)
	{
		if (actor->looking_direction_type == _actor_direction_target ||
			(actor->looking_direction_type == _actor_direction_prop && actor->looking_prop_ref_index == actor->prop_ref_index))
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
	actor->idle_aiming_direction_type = _actor_direction_vector;
	actor->idle_aiming_direction = actor->forward;
	actor->idle_looking_direction_type = _actor_direction_vector;
	actor->idle_looking_direction = actor->forward;
}

// Decrements the idle aim and look timers without letting them fall below zero.
// @retail 0x297600
PRIVATE void actor_count_down_idle_look(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	/* The limit is applied to floating point values. Written this way to match the original's code. */
	real aim_ticks = (real)(actor->idle_aiming_timer - 1);
	actor->idle_aiming_timer = (long)(aim_ticks > 0.f ? aim_ticks : 0.f);
	real look_ticks = (real)(actor->idle_looking_timer - 1);
	actor->idle_looking_timer = (long)(look_ticks > 0.f ? look_ticks : 0.f);
}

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
		vector2f aim_horizontal;
		aim_horizontal.xy = aim->xy;
		point2f reference_horizontal = reference->xy;
		if (normalize2d_fast(&aim_horizontal) > 0.f &&
			normalize2d(&reference_horizontal) > 0.f)
		{
			real aim_horizontal_y = aim_horizontal.j;
			if (reference_horizontal.x * aim_horizontal.i + reference_horizontal.y * aim_horizontal_y > cosine)
				result = true;
		}
	}
	return result;
}

// Scores how much a prop draws the actor's attention.
// A body scores more for the first seven seconds that the actor records it as dead.
// The first part of the score is dropped for the actor's own vehicle and for anyone in it,
// but also when both are on foot, since neither has a vehicle then.
// @retail 0x296600
real actor_score_prop_interest(long actor_index, long prop_ref_index)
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
	if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
	{
		if (state->has_depleted_body)
		{
			short depleted_body_ticks = state->depleted_body_ticks;
			interest = k_recent_body_seconds > (real)depleted_body_ticks * g_game_time_globals->seconds_per_tick
				? k_recent_body_interest : k_old_body_interest;
		}
		else
			interest = prop_get(reference->prop_index)->is_hostile ? k_hostile_interest : k_nonhostile_interest;
	}
	else if (prop_get(reference->prop_index)->is_hostile && reference->state >= _prop_remembered)
		interest = k_remembered_hostile_interest;

	if (reference->object_index == actor->vehicle_index || state->vehicle_index == actor->vehicle_index)
		interest = 0.f;

	// Riding in a vehicle amplifies the bonuses for motion and gunfire.
	real bonus_scale = state->vehicle_index == NONE ? 1.f : k_vehicle_interest_scale;
	if (view)
	{
		switch (view->speed_category)
		{
		case _prop_speed_slow:
			interest += bonus_scale * k_slow_motion_interest;
			break;
		case _prop_speed_moderate:
			interest += bonus_scale;
			break;
		case _prop_speed_fast:
			interest += bonus_scale * k_fast_motion_interest;
			break;
		}
	}
	if (state->has_fired_recently)
		interest += bonus_scale * k_recent_fire_interest;

	// Untracked props get the same discount as distant ones.
	if (view)
	{
		switch (view->distance_category)
		{
		case _prop_distance_close:
			return interest * k_close_interest_scale;
		case _prop_distance_far:
			return interest * k_far_interest_scale;
		case _prop_distance_distant:
			break;
		default:
			return interest;
		}
	}
	return interest * k_distant_interest_scale;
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

CHECK_SIZE(s_actor_looking_properties, 0x50);
CHECK_OFFSET(s_actor_looking_properties, idle_looking_angle, 0x24);
CHECK_OFFSET(s_actor_looking_properties, moving_looking_angle, 0x2c);

// Returns the unit record for an object index.
// Passing the index to a function keeps its load ahead of the object table lookup.
static inline s_unit_record *actor_looking_object_get(long object_index)
{
	return UNIT_RECORD_AT(object_index);
}

// Returns true if it writes all four cosines for the actor's aim and look limits.
// Without character looking settings it returns false and leaves the outputs alone.
// Drivers with a character vehicle entry take their aim limit from it. Passengers with a seat
// use the wider side of its yaw range. Only the alert activity selects the moving angles.
// @retail 0x2973f0
PRIVATE bool actor_get_look_limits(long actor_index, real *looking_cosine, real *aiming_cosine,
	real *idle_aiming_cosine, real *idle_looking_cosine)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (properties)
	{
		*aiming_cosine = properties->aiming_cosine;
		result = true;
		if (actor->is_driver)
		{
			s_unit_record *vehicle = actor_looking_object_get(actor->vehicle_index);
			s_character_vehicle_entry *vehicle_settings = actor_get_character_vehicle_entry(actor_index, vehicle->definition_index);
			if (vehicle_settings)
				*aiming_cosine = (real)cos(vehicle_settings->aiming_angle);
		}
		else if (actor->is_passenger)
		{
			s_unit_record *unit = actor_looking_object_get(actor->unit_index);
			if (unit->parent_seat_index != NONE)
			{
				s_unit_record *parent = actor_looking_object_get(unit->parent_index);
				s_unit_definition *definition =
					(s_unit_definition *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
				s_unit_seat_definition *seat = &((s_unit_seat_definition *)definition->unit.seats.address)[unit->parent_seat_index];
				real negative_yaw_extent = 0.f - seat->minimum_yaw;
				*aiming_cosine = (real)cos(negative_yaw_extent > seat->maximum_yaw ? negative_yaw_extent : seat->maximum_yaw);
			}
		}
		*looking_cosine = properties->looking_cosine;
		if (actor->activity_mode == _activity_alert)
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

// Draws the time in ticks for which an idle direction is held. At k_alert_hazard or above the actor
// uses the character's alert ranges. With extended set, both bounds increase by half.
// Without settings the duration is always three seconds.
// @retail 0x297c10
PRIVATE long actor_choose_idle_look_duration(long actor_index, bool alternate_range, bool extended)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long result = g_game_time_globals->ticks_per_second * k_default_idle_seconds;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (properties)
	{
		real lower, upper;
		if (actor->alert_state >= k_alert_hazard)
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
			lower *= k_extended_idle_time_scale;
			upper *= k_extended_idle_time_scale;
		}
		/* The product is rounded to a whole tick only at the end. Written this way to match the original's
		   code. */
		real fraction = (real)random_next(&g_random_seeds->deterministic_seed) * k_slot_random_scale;
		real ticks = (lower + (upper - lower) * fraction) * g_game_time_globals->ticks_per_second;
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

// Returns true if the actor can choose a new idle direction. Airborne actors, bipeds in vertical
// animation, moving actors at alert activity or above and actors blocked by an animation cannot.
// @retail 0x2982f0
PRIVATE bool actor_can_choose_idle_direction(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	if (actor->is_airborne)
		result = false;
	else
	{
		s_unit_record *unit = actor_looking_object_get(actor->unit_index);
		if (unit->object_type == _object_kind_biped &&
			((s_biped_record *)unit)->physics_mode == _biped_physics_vertical_animation)
			result = false;
		else if (actor->activity_mode >= _activity_alert && actor->is_moving)
			result = false;
		else if (unit_animation_blocks_new_action(actor->unit_index))
			result = false;
	}
	return result;
}

// Normalizes the vector in place and returns its original length. Below k_real_math_minimum_length
// it leaves the vector unchanged and returns zero.
// This helper calls magnitude3d to match the original's code. The inline normalizer computes its own length.
static inline real actor_looking_normalize3d(vector3f *vector)
{
	real magnitude = magnitude3d(vector);
	if (!(fabs(magnitude) < k_real_math_minimum_length))
	{
		vector3f_scale(vector, 1.f / magnitude, vector);
		return magnitude;
	}
	return 0.f;
}

// Returns true if it finds and writes a direction with some clear space ahead.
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
	// Even a vertical gaze needs a horizontal pitch axis.
	vector3f pitch_axis;
	vector3f_assign(&pitch_axis, -forward->j, forward->i, 0.f);
	if (actor_looking_normalize3d(&pitch_axis) == 0.f)
		pitch_axis = *g_real_math_left3d;
	// Without collision tests, draw all ten directions but choose none.
	for (short attempt = 0; attempt < k_idle_direction_attempts; ++attempt)
	{
		clear = true;
		dword *seed = &g_random_seeds->deterministic_seed;
		real yaw = random_real_between(seed, __FILE__, __LINE__, yaw_lower, yaw_upper);
		real pitch = random_real_between(seed, __FILE__, __LINE__, pitch_lower, pitch_upper);
		vector3f candidate = *forward;
		vector3d_apply_axis_rotation(&candidate, &pitch_axis, (real)sin(pitch), (real)cos(pitch));
		vector3d_apply_axis_rotation(&candidate, g_real_math_up3d, (real)sin(yaw), (real)cos(yaw));
		// Take the first direction clear for three units.
		if (test_collision)
		{
			s_collision_trace_buffer collision;
			collision.result.material_type = NONE;
			vector3f ray;
			vector3f_scale(&candidate, k_idle_ray_length, &ray);
			clear = !collision_trace_line((k_collision_level_flag | k_collision_entering_solid_flag |
				k_collision_any_hit_flag), origin, &ray, NONE, NONE, &collision.result);
			if (clear)
			{
				actor_looking_normalize3d(&candidate);
				*direction = candidate;
				result = true;
				break;
			}
			real fraction = collision.result.t;
			if (fraction > best_fraction)
			{
				best_fraction = fraction;
				best_direction = candidate;
			}
		}
	}
	// If every ray hit something, look toward the farthest hit.
	if (!clear && best_fraction > 0.f)
	{
		actor_looking_normalize3d(&best_direction);
		*direction = best_direction;
		result = true;
	}
	return result;
}

// The direction type selects an index, a point or a vector. Path, target and hazard use the actor itself.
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

CHECK_SIZE(s_actor_direction_specification, 0x10);
CHECK_OFFSET(s_actor_direction_specification, vector, 4);

// The pointer starts at the type field so the resolver can tell how to read the payload four bytes later.
#define ACTOR_DIRECTION(actor, field) ((s_actor_direction_specification *)&(actor)->field##_direction_type)

// Returns true if it resolves the request to a unit vector in direction.
// For a point target, it also sets has_target_point and writes aim_position if both are supplied.
// Failed requests and directions without a point leave both point outputs alone.
// @retail 0x2967b0
bool actor_resolve_direction(long actor_index, s_actor_direction_specification *specification,
	bool aiming, vector3f *direction, bool *has_target_point, point3f *aim_position)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result;
	bool targets_point;
	targets_point = result = false;
	point3f point;
	s_prop_datum *reference;
	s_actor_object_observation *state;
	long weapon_index;
	point3f origin;

	switch (specification->type)
	{
	case _actor_direction_path:
	{
		if (!actor->is_moving)
			goto done;
		*direction = actor->path_direction;
		// On foot at alert activity, use the next leg within one unit of an intermediate waypoint.
		if (actor_is_following_path(actor_index) && actor->vehicle_index == NONE &&
			actor->activity_mode == _activity_alert && actor->route.index < actor->route.count - 1 &&
			magnitude3d(&actor->path_direction) < k_next_leg_distance)
		{
			s_actor_look_path const *route = &actor->route;
			path_point_vector_between(&route->points[route->index].node,
				&route->points[route->index + 1].node, direction);
		}
		goto normalize_direction;
	}

	case _actor_direction_target:
		// For a recent sighting, aim at a target marker on the root object or the torso and look at the eyes or sight point.
		if (actor->prop_ref_index == NONE)
			goto done;
		reference = prop_ref_get(actor->prop_ref_index);
		state = prop_state_get_from_ref(reference);
		targets_point = true;
		if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
		{
			if (aiming)
			{
				long object_index = object_get_root(reference->object_index);
				if (!actor->has_checked_target_marker)
				{
					actor_select_target_marker(actor_index, object_index);
					actor->has_checked_target_marker = true;
				}
				s_object_marker marker;
				if (actor->target_marker && object_find_markers(object_index, actor->target_marker, &marker, 1, false))
					point = marker.matrix.position;
				else
					point = state->torso_marker_point;
				goto aim_at_point;
			}
			long object_index = reference->object_index;
			s_unit_record *object = actor_looking_object_get(object_index);
			if (((1 << object->object_type) & k_object_unit_mask) && object->controlling_player != NONE)
				unit_get_eye_position(object_index, &point);
			else
				point = state->sight_point;
			goto aim_at_point;
		}
		else if (state->sample_ticks != NONE)
		{
			// Recover the last known position even if the path node has moved.
			path_point_get_world_position(&state->path_position, &point);
			if (!aiming)
				actor_predict_aim_origin(reference->object_index, _aim_origin_head, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case _actor_direction_prop:
		// An explicit prop can be different from the current firing target.
		reference = (s_prop_datum *)record_pool_lookup(g_prop_references, specification->index);
		if (!reference)
			goto done;
		state = prop_state_get_from_ref(reference);
		targets_point = true;
		if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
		{
			long object_index = reference->object_index;
			s_unit_record *object = actor_looking_object_get(object_index);
			if (((1 << object->object_type) & k_object_unit_mask) && !aiming)
			{
				if (object->controlling_player != NONE)
					unit_get_eye_position(object_index, &point);
				else
					unit_locate_head(object_index, &point);
			}
			else
				ai_object_get_position(object_index, &point);
			goto aim_at_point;
		}
		else if (reference->state >= _prop_perceived && state->sample_ticks != NONE)
		{
			path_point_get_world_position(&state->path_position, &point);
			if (!aiming)
				actor_predict_aim_origin(reference->object_index, _aim_origin_head, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case _actor_direction_point:
		point = specification->point;
		targets_point = true;
		goto aim_at_point;

	case _actor_direction_vector:
		*direction = specification->vector;
		goto normalize_direction;

	case _actor_direction_hazard:
		if (actor->hazard_type <= _hazard_none)
			goto done;
		point = actor->hazard_position;
		targets_point = true;
		goto aim_at_point;

	case _actor_direction_object:
		{
			// An object request bypasses the actor's observations.
			long object_index = specification->index;
			if (object_index == actor->unit_index)
				goto done;
			s_unit_record *object = (s_unit_record *)object_try_get(object_index, k_object_all_bits_mask);
			if (!object)
				goto done;
			if (((1 << object->object_type) & k_object_unit_mask) && !aiming)
			{
				if (object->controlling_player != NONE)
					unit_get_eye_position(object_index, &point);
				else
					unit_locate_head(object_index, &point);
			}
			else
				ai_object_get_position(object_index, &point);
			targets_point = true;
			goto aim_at_point;
		}
	default:
		goto done;
	}

aim_at_point:
	// Fall back to a straight line from the aim origin if the barrel aim call fails.
	if (aiming)
	{
		weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			actor_get_aim_origin(actor_index, &origin);
			// The volatile read is written this way to match the original's code.
			result = actor_aim_weapon_barrel(*(long const volatile *)&actor_index, weapon_index,
				k_first_weapon_barrel, &origin, &point, false, direction, NULL, NULL, NULL, NULL);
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
	// Gaze and unarmed aim start at the head.
	vector3d_from_points3d(&actor->head_position, &point, direction);
normalize_direction:
	result = vector3f_normalize_get_length(direction) > 0.f;
	if (!result)
		goto done;
	if (!targets_point)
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

// Saves an aim direction for steering when the actor aims on the move or aims to fire.
// If the actor aims along a path that ends, it resets the aim mode to default and leaves
// the saved direction and its validity flag unchanged.
// @retail 0x296580
void actor_update_movement_aim(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	// Keep the second lookup for the original compiler. Losing the path resets the aim mode but leaves the saved
	// movement aim alone.
	if (actor->aiming_direction_type == _actor_direction_path && !actor_looking_get(actor_index)->route.active)
	{
		actor->aiming_mode = _actor_aim_default;
		return;
	}
	if (actor->aiming_mode >= _actor_aim_while_moving &&
		actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, aiming),
			true, &actor->movement_aiming_direction, NULL, NULL))
		actor->movement_aiming_valid = true;
	else
		actor->movement_aiming_valid = false;
}

// Tests whether a requested aim or gaze fits the character's yaw and pitch limits, allowing
// 0.01 radians of slack. Returns true without testing if can_look_freely is set, the settings
// or direction are missing, or either horizontal vector cannot be normalized.
// @retail 0x297a50
PRIVATE bool actor_is_within_look_limits(long actor_index, bool aiming, s_actor_direction_specification *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (actor->can_look_freely)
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
				if (fabs(yaw) > properties->aiming_yaw + k_look_limit_tolerance ||
					fabs(pitch) > properties->aiming_pitch + k_look_limit_tolerance)
					result = false;
			}
			else if (fabs(yaw) > properties->looking_yaw + k_look_limit_tolerance ||
				fabs(pitch) > properties->looking_pitch + k_look_limit_tolerance)
				result = false;
		}
	}
	return result;
}

/* 10, 10 and 5 degrees in radians. They are set at start-up, as in the original. */
real g_actor_idle_look_pitch_limit, g_actor_idle_look_yaw_range, g_actor_idle_look_pitch_range;
static bool const initialize_actor_look_limits =
	(g_actor_idle_look_pitch_limit = k_idle_pitch_limit,
	 g_actor_idle_look_yaw_range = k_idle_yaw_range,
	 g_actor_idle_look_pitch_range = k_idle_pitch_range, true);

// Returns true if it finds a random direction with clear space for an idle aim or glance.
// It searches around the facing, current aim or idle aim. Vehicle steering narrows the character
// limits and the bounds around the idle aim but leaves the range around the current aim unchanged.
// On failure it writes the actor's forward vector and returns false.
// @retail 0x297660
PRIVATE bool actor_choose_idle_direction(long actor_index, bool use_aiming_direction, bool use_character_bounds,
	s_actor_direction_specification *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	real yaw_lower = 0.f, yaw_upper = 0.f, pitch_lower = 0.f, pitch_upper = 0.f;
	real scale = 1.f;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (properties)
	{
		vector3f base;
		if (actor->steering_mode > _actor_skip_steering)
			scale = k_vehicle_steering_angle_scale;
		if (use_character_bounds)
		{
			// Limit both sides of the character's pitch range around the horizontal.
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
			// Center the glance on the current aim or the last idle aim.
			if (use_aiming_direction)
				base = actor->aiming_direction;
			else if (!actor_resolve_direction(actor_index,
				ACTOR_DIRECTION(actor, idle_aiming), false, &base, NULL, NULL))
				base = actor->forward;
			vector3f horizontal = base;
			horizontal.k = 0.f;
			if (vector3f_normalize_get_length(&horizontal) != 0.f)
			{
				vector3f aiming_horizontal = actor->aiming_direction;
				aiming_horizontal.k = 0.f;
				if (vector3f_normalize_get_length(&aiming_horizontal) != 0.f)
				{
					// Each aiming angle is followed by its matching look angle.
					real *angles = actor->activity_mode == _activity_alert
						? &properties->moving_aiming_angle : &properties->idle_aiming_angle;
					if (use_aiming_direction)
					{
						// Allow the full asymmetric sweep around the current aim.
						yaw_lower = 0.f - angles[_idle_aim];
						yaw_upper = angles[_idle_look];
						pitch_lower = -k_idle_pitch_limit;
						pitch_upper = k_idle_pitch_limit;
					}
					else
					{
						// Clip the glance around the idle aim to the remaining turn range.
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
						real yaw_limit = angles[_idle_aim] * scale;
						real negative_yaw_limit = 0.f - yaw_limit;
						if (!(yaw_minimum > negative_yaw_limit))
							yaw_minimum = negative_yaw_limit;
						if (yaw_maximum > yaw_limit)
							yaw_maximum = yaw_limit;
						real pitch_lower_limit = scale * -k_idle_pitch_limit;
						if (!(pitch_minimum > pitch_lower_limit))
							pitch_minimum = pitch_lower_limit;
						real pitch_upper_limit = scale * k_idle_pitch_limit;
						if (pitch_maximum > pitch_upper_limit)
							pitch_maximum = pitch_upper_limit;

						// The sampler takes offsets from the chosen direction.
						yaw_lower = yaw_minimum - yaw;
						yaw_upper = yaw_maximum - yaw;
						pitch_lower = pitch_minimum - pitch;
						pitch_upper = pitch_maximum - pitch;
					}
				}
			}
		}

		specification->type = _actor_direction_vector;
		result = actor_sample_clear_direction(&actor->head_position, &base, true,
			yaw_lower, yaw_upper, pitch_lower, pitch_upper, &specification->vector);
	}

	// Fall back to the facing if no ray advances.
	if (!result)
	{
		specification->type = _actor_direction_vector;
		specification->vector = actor->forward;
	}
	return result;
}

// Returns true if it finds and writes a winning direction that passes the angle test.
// If the way ahead is blocked within 1.25 units, it compares eight directions out to 5 units.
// It favors longer clear stretches and closer alignment. Even a blocked direction can win.
// It rotates the original facing to get the candidates but compares them with the facing in
// path coordinates. The winner must differ from that vector by more than about 45 degrees.
// Otherwise it returns false. It converts the winner to world coordinates after the test.
// Written this way to match the original's code.
// @retail 0x297d30
PRIVATE bool actor_find_open_direction(long actor_index, s_actor_direction_specification *specification)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_pathfinding_data *pathfinding = NULL;
	if (structure->pathfinding_count > 0)
		pathfinding = structure->pathfinding;
	if (actor->vehicle_index == NONE && !actor->is_flying && !actor->is_airborne)
	{
		actor_update_path_location(actor_index);
		if (actor->path_location.sector_index != NONE)
		{
			vector3f const *facing = &actor->forward;
			vector3f forward = *facing;
			forward.k = 0.f;
			real length = vector3f_normalize_get_length(&forward);
			if (length > 0.f)
			{
				path_node_vector_from_world(actor->path_location.point.binding_index, &forward, &forward);
				point3f const *origin = &actor->path_location.point.point;
				s_path_trace_result trace;
				path_trace_sectors(actor->path_location.sector_index, NULL, &trace, pathfinding,
					origin, NONE, &forward, k_blocked_ahead_distance, 0);
				bool blocked = trace.blocked != false;
				if (blocked)
				{
					// Score each eighth turn by its clear distance and alignment.
					long const direction_count = 8;
					vector3f directions[direction_count];
					short best_index = NONE;
					real best_score = 0.f;
					for (short turn = 0; turn < direction_count; ++turn)
					{
						directions[turn] = *facing;
						real fraction = 1.f;
						real angle = (real)turn * k_open_direction_step;
						vector3d_apply_axis_rotation(&directions[turn], g_real_math_up3d, (real)sin(angle), (real)cos(angle));
						path_trace_sectors(actor->path_location.sector_index, NULL, &trace, pathfinding,
							origin, NONE, &directions[turn], k_open_direction_distance, 0);
						blocked = trace.blocked != false;
						if (blocked)
						{
							real distance = trace.distance;
							fraction = distance * k_inverse_open_direction_distance;
						}
						real score = dot3f(&directions[turn], &forward);
						score = (k_minimum_facing_weight > score ? k_minimum_facing_weight : score) * fraction;
						if (score > best_score)
						{
							best_score = score;
							best_index = turn;
						}
					}
					if (best_index != NONE)
					{
						if (k_open_direction_cosine > dot3f(&directions[best_index], &forward))
						{
							path_node_vector_to_world(actor->path_location.point.binding_index,
								&directions[best_index], &directions[best_index]);
							specification->type = _actor_direction_vector;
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

// Writes the requested idle aim or gaze and always returns true. If the request cannot be resolved,
// it writes the actor's forward vector. With use_aiming_limits set, it checks the aiming limits
// and uses the alternate time range. Otherwise it checks the gaze limits and uses the usual range.
// When the aim expires or exceeds its limits, the actor renews it and resets both timers and
// directions. Only a gaze request can then renew the glance alone if it expires or exceeds its limits.
// @retail 0x2980d0
PRIVATE bool actor_update_idle_direction(long actor_index, bool looking, bool use_aiming_limits, vector3f *direction)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);

	// Turn both aim and gaze toward an opening when the path ahead is blocked.
	if (use_aiming_limits && actor->can_look_freely && actor->can_update_path &&
		actor_find_open_direction(actor_index, ACTOR_DIRECTION(actor, idle_aiming)))
	{
		actor->idle_aiming_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, true);
		actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, false);
		*ACTOR_DIRECTION(actor, idle_looking) = *ACTOR_DIRECTION(actor, idle_aiming);
		actor->requires_precise_facing = true;
	}
	else
	{
		// A new idle aim can inherit a glance with more than a second left.
		if (actor->idle_aiming_timer == 0 ||
			!actor_is_within_look_limits(actor_index, use_aiming_limits, ACTOR_DIRECTION(actor, idle_aiming)))
		{
			if (use_aiming_limits && (random_next(&g_random_seeds->deterministic_seed) & k_idle_choice_bit_mask) > 0 &&
				actor->idle_looking_timer > g_game_time_globals->ticks_per_second &&
				actor_is_within_look_limits(actor_index, use_aiming_limits, ACTOR_DIRECTION(actor, idle_looking)))
				*ACTOR_DIRECTION(actor, idle_aiming) = *ACTOR_DIRECTION(actor, idle_looking);
			else
				actor_choose_idle_direction(actor_index, true, use_aiming_limits, ACTOR_DIRECTION(actor, idle_aiming));
			actor->idle_aiming_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, true);
			actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, false);
			*ACTOR_DIRECTION(actor, idle_looking) = *ACTOR_DIRECTION(actor, idle_aiming);
		}

		// A glance can expire before the aim it started from.
		if (looking && (actor->idle_looking_timer == 0 ||
			!actor_is_within_look_limits(actor_index, use_aiming_limits, ACTOR_DIRECTION(actor, idle_looking))))
		{
			actor_choose_idle_direction(actor_index, false, use_aiming_limits, ACTOR_DIRECTION(actor, idle_looking));
			actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, false);
		}
	}

	bool resolved;
	if (looking)
		resolved = actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, idle_looking),
			use_aiming_limits, direction, NULL, NULL);
	else
		resolved = actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, idle_aiming),
			use_aiming_limits, direction, NULL, NULL);
	if (!resolved)
		*direction = actor->forward;
	return true;
}

// Chooses aim and gaze for the unit. For aim, cover, firing, an eligible override and the aiming mode take
// precedence in that order. An out-of-cone aim normally falls back to reference_vector. While peeking,
// the actor keeps an aim outside the cone for requested aim, aim while moving and aim to fire.
// It also asks to leave the pose if the animation allows a new action.
// @retail 0x298370
void actor_update_looking(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long unit_index;
	bool using_idle_direction = false;
	bool peeking_with_requested_aim = false;
	bool has_target_point = false;
	s_unit_pose_mode pose(unit_action_get_pose_mode(actor->unit_index).value);
	point3f look_point;

	actor_count_down_idle_look(actor_index);
	actor->aiming_direction = actor->forward;
	actor->looking_direction = actor->forward;

	real looking_cosine, aiming_cosine;
	// actor_get_look_limits writes both idle cosines on success. Only the aiming cone is tested below.
	real idle_cosines[k_idle_direction_count];
	bool ignore_aim_cone = false;
	if (actor_get_look_limits(actor_index, &looking_cosine, &aiming_cosine,
		&idle_cosines[_idle_aim], &idle_cosines[_idle_look]))
	{
		vector3f direction;
		bool has_aim_direction = false;

		// In cover the head marker sets the aim. Otherwise a shot takes precedence.
		if (pose.value == _unit_pose_cover)
		{
			s_object_marker marker;
			unit_index = actor->unit_index;
			if (object_find_markers(unit_index, _marker_head, &marker, 1, false) > 0)
			{
				direction = marker.matrix.forward;
				direction.k = 0.f;
				has_aim_direction = vector3f_normalize_get_length(&direction) > 0.f;
				aiming_cosine = -1.f;
			}
		}
		else if (actor_is_firing_at_target(actor_index) && !actor->ignores_firing_direction)
		{
			direction = actor->combat_direction;
			has_aim_direction = vector3f_normalize_get_length(&direction) > 0.f;
		}
		else if (actor->activity_mode < _activity_alert && actor->override_ticks > 0 &&
			(actor->aiming_mode < _actor_aim_to_fire || actor->override_priority >= k_fire_override_priority))
		{
			if (actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, override),
				true, &direction, NULL, NULL))
			{
				has_aim_direction = true;
				ignore_aim_cone = true;
			}
		}
		else
		{
			// Follow the path during alert movement. Otherwise the default can choose an idle aim.
			switch (actor->aiming_mode)
			{
			case _actor_aim_default:
				if (actor->activity_mode >= _activity_alert && actor->is_moving)
				{
					s_actor_direction_specification movement;
					movement.type = _actor_direction_path;
					if (actor_resolve_direction(actor_index, &movement, true, &direction, NULL, NULL))
					{
						has_aim_direction = true;
						ignore_aim_cone = true;
					}
				}
				/* fall through */
			case _actor_aim_idle:
				if (actor_can_choose_idle_direction(actor_index) &&
					actor_update_idle_direction(actor_index, false, true, &direction))
				{
					has_aim_direction = true;
					using_idle_direction = true;
				}
				break;
			case _actor_aim_requested:
			case _actor_aim_while_moving:
			case _actor_aim_to_fire:
				if (actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, aiming),
					true, &direction, NULL, NULL))
				{
					has_aim_direction = true;
					if (pose.value == _unit_pose_peek)
					{
						peeking_with_requested_aim = true;
						aiming_cosine = k_peeking_aim_cosine;
					}
				}
				break;
			}
		}

		// A peeking actor may leave its pose to keep an aim outside the cone.
		if (has_aim_direction && (actor->can_look_freely || ignore_aim_cone ||
			actor_direction_is_within_cone(aiming_cosine, &actor->forward, &direction, actor->is_flying)))
		{
			actor->aiming_direction = direction;
			actor->aiming = true;
		}
		else if (has_aim_direction && peeking_with_requested_aim)
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
				unit_request_by_type(actor->unit_index, _unit_request_exit_pose);
			actor->aiming_direction = direction;
			actor->aiming = true;
		}
		else
		{
			actor->aiming_direction = actor->reference_vector;
			actor->aiming = false;
		}

		// Gaze can follow an override even during alert activity.
		vector3f looking;
		bool has_look_direction = false;
		if (pose.value == _unit_pose_cover)
		{
			looking = actor->aiming_direction;
			has_look_direction = true;
		}
		else if (actor->override_ticks > 0 &&
			(actor->aiming_mode < _actor_aim_to_fire || actor->override_priority >= k_fire_override_priority))
		{
			if (actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, override),
				false, &direction, &has_target_point, &look_point))
			{
				looking = direction;
				has_look_direction = true;
			}
		}
		else
		{
			switch (actor->looking_mode)
			{
			case _actor_look_default:
			case _actor_look_idle:
				// The actor looks where it aims while engaged or unable to glance around.
				if (actor->aiming_mode >= _actor_aim_to_fire || actor->threat_level >= _threat_remembered ||
					(actor->activity_mode >= _activity_alert && actor->is_moving) ||
					!actor_can_choose_idle_direction(actor_index) ||
					(using_idle_direction && actor->alert_state >= k_alert_fast_notice))
				{
					looking = actor->aiming_direction;
					has_look_direction = true;
				}
				else if (actor_update_idle_direction(actor_index, true, false, &direction))
				{
					looking = direction;
					has_look_direction = true;
					using_idle_direction = true;
				}
				break;
			case _actor_look_requested:
				if (actor_resolve_direction(actor_index, ACTOR_DIRECTION(actor, looking),
					false, &direction, &has_target_point, &look_point))
				{
					looking = direction;
					has_look_direction = true;
				}
				break;
			}
		}
		if (has_look_direction)
			actor->looking_direction = looking;
		else
			actor->looking_direction = actor->forward;

		// A free turn sets the facing reference sent to the unit this tick.
		if (!using_idle_direction)
			actor_reset_idle_directions(actor_index);
		if (actor->can_look_freely)
		{
			actor->reference_vector = actor->aiming_direction;
			actor->can_look_freely = false;
		}
	}

	// Non-flying actors use only the horizontal reference.
	if (!actor->is_flying)
	{
		actor->reference_vector.k = 0.f;
		if (vector3f_normalize_get_length(&actor->reference_vector) == 0.f)
			actor->reference_vector = actor->forward;
	}
	if (actor->override_ticks > 0 && --actor->override_ticks <= 0)
		actor->override_priority = k_default_override_priority;

	// When the actor is not following a path, use the current perch animation to tell which side it faces.
	if (actor->aiming)
	{
		unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && !actor_is_following_path(actor_index) &&
			pose.value == _unit_pose_perch)
		{
			long mode_name, action_name;
			unit_index = actor->unit_index;
			if (unit_animation_get_current_names(unit_index, &mode_name, &action_name))
			{
				bool on_perch_zero;
				switch (mode_name)
				{
				case _animation_perch_0:
					on_perch_zero = true;
					break;
				case _animation_perch_1:
					on_perch_zero = false;
					break;
				default:
					goto turn_done;
				}
				/* Aiming over 20 degrees to the other side triggers a request to switch perch sides. */
				point2f aiming = actor->aiming_direction.xy;
				point2f forward = actor->forward.xy;
				if (normalize2d(&aiming) > 0.f && normalize2d(&forward) > 0.f)
				{
					real yaw = vector2f_signed_angle_between((vector2f *)&forward, (vector2f *)&aiming);
					bool wants_perch_zero = yaw > 0.f;
					if (wants_perch_zero != on_perch_zero && fabs(yaw) > k_perch_turn_angle)
					{
						s_unit_request request;
						request.type = _unit_request_perch_pose;
						// Positive yaw selects perch variant zero.
						request.perch_pose.animation_variant = !wants_perch_zero;
						object_get_world_position(unit_index, &request.perch_pose.point);
						// This assigns actor->forward to request.perch_pose.facing.
						// The copy uses a byte offset to match the original's code.
						*(vector3f *)((byte *)&request + (long)offsetof(s_unit_request, perch_pose.facing)) = actor->forward;
						unit_request_dispatch(unit_index, &request);
					}
				}
			}
		}
	}
turn_done:
	// Fade out all animation channels when the dialogue timer expires.
	if (actor->dialogue_animation_ticks > 0 && --actor->dialogue_animation_ticks <= 0)
		unit_animation_channel_blend_set(actor->unit_index, NONE, 1.f, k_dialogue_blend_time);

	// Pass the three directions and any explicit look point to the unit.
	actor->output_reference = actor->reference_vector;
	actor->output_aiming = actor->aiming_direction;
	actor->output_looking = actor->looking_direction;
	// The facing flag uses a separate actor lookup to match the original's code.
	s_actor_looking_view *output = actor_looking_get(actor_index);
	if (actor->requires_precise_facing)
		output->output_flags |= (long)k_precise_facing_flag;
	else
		output->output_flags &= ~(long)k_precise_facing_flag;
	if (has_target_point)
	{
		actor->output_flags |= (long)k_look_point_flag;
		actor->output_point = look_point;
	}
	actor->output_aiming_mode = actor->alert_state < k_alert_hazard;
}

/* Returns true if it writes the muzzle position of the unit's current weapon.
   Returns false if the unit has no weapon or the primary barrel has no matching marker. */
PRIVATE inline bool actor_weapon_position(long unit_index, point3f *position)
{
	s_unit_record *unit = (s_unit_record *)object_get(unit_index);
	short slot = unit->current_weapon_index;
	bool result = false;

	if (slot != NONE)
	{
		long weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE)
			result = weapon_barrel_get_position(weapon_index, k_first_weapon_barrel, position);
	}
	return result;
}

/* Finds the point an actor aims from. With weapon_holder_index set, uses the weapon holder's muzzle
   or, failing that, the unit's eyes. Otherwise uses the unit's own muzzle or its head position last
   recorded by the actor. */
// @retail 0x1fc710
void actor_get_aim_origin(long actor_index, point3f *position)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->weapon_holder_index != NONE)
	{
		if (!actor_weapon_position(actor->weapon_holder_index, position))
			unit_get_eye_position(actor->unit_index, position);
	}
	else if (!actor_weapon_position(actor->unit_index, position))
	{
		*position = actor->head_position;
	}
}
