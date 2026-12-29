// @flags /O2 /Ob1 /arch:SSE /Gr
/* Decides where an actor points its weapon and where it looks. It resolves the requests that the actor's
   behaviors make, checks aim limits when they apply and can choose idle glances without a request.
   actor_update_looking brings the requests together near the end. Before that, actor_update_movement_aim
   saves a direction for steering. actor_get_aim_origin finds the point the actor aims from.
   The target tests tell the firing code what the actor requested. actor_score_prop_interest rates
   what catches the actor's eye. */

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
	k_default_idle_seconds = 3,
	k_idle_direction_attempts = 10,
	k_idle_choice_bit_mask = 0x8000,
	k_precise_facing_flag = 8,
	k_look_point_flag = 0x8000
};

// The two sides of the yaw sweep for idle directions, in the order in which the character settings store them.
enum
{
	_yaw_limit_negative = 0,
	_yaw_limit_positive = 1,
	k_yaw_limit_count = 2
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
#define k_idle_ray_scale 3.f
#define k_next_leg_distance 1.f
#define k_look_limit_tolerance 0.01
#define k_idle_pitch_limit 0.17453292f
#define k_idle_yaw_range 0.17453292f
#define k_idle_pitch_range 0.08726646f
#define k_vehicle_steering_angle_scale 0.6f
#define k_blocked_ahead_distance 1.25f
#define k_open_direction_distance 5.f
#define k_inverse_open_direction_distance 0.2f
#define k_minimum_facing_weight 0.6f
#define k_open_direction_dot_limit 0.7f
#define k_peeking_aim_cosine 0.70710677f
#define k_perch_turn_angle 0.34906584f
#define k_dialogue_blend_time 2.5f

// The actor's stored route, laid over the path fields of s_actor_view. Each node starts twelve bytes into its path
// entry there.
struct s_actor_look_path
{
	bool active; // A valid path can still be paused.
	byte unknown01[0x2d - 1];
	char count;
	char index;
	byte unknown2f[0x3c - 0x2f];
	s_actor_path_point points[k_actor_path_step_count];
};

CHECK_SIZE(s_actor_look_path, 0xac);
CHECK_OFFSET(s_actor_look_path, points, 0x3c);

// This view groups the path nodes and exposes idle directions as whole vectors.
// A prop represents an object or swarm known to the group. When the direction type selects
// a prop, the first four bytes of the vector hold the actor's prop reference index.
struct s_actor_looking_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool can_update_path;
	byte unknown041[0x54 - 0x41];
	long character_index;
	byte unknown058[0x84 - 0x58];
	short activity_mode; // What the actor is doing, such as retreating.
	short alert_state; // How alert it is, from inactive through fast notice to combat.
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
	long current_target_prop_ref_index;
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
	vector3f path_direction; // Waypoint offset, direct movement, vehicle recovery or forward flight lookahead.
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
	bool can_turn_freely;
	bool requires_precise_facing;
	byte unknown6d3;
	vector3f reference_facing;
	vector3f aiming_direction;
	vector3f looking_direction;
	bool aiming;
	byte unknown6f9[0x758 - 0x6f9];
	vector3f combat_direction;
	byte unknown764[0x80c - 0x764];
	short output_aiming_mode;
	byte unknown80e[2];
	dword unit_action_requests;
	byte unknown814[0x828 - 0x814];
	vector3f output_facing;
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

// Returns the whole actor record through this file's view. Check a direction's type before reading its vector.
static inline s_actor_looking_view *actor_looking_get(long actor_index)
{
	return (s_actor_looking_view *)g_actors->data + (actor_index & k_record_pool_index_mask);
}

// Tells whether the actor is aiming and its aim request names the target or its prop.
// Neither test requires a current target.
// @retail 0x298b60
bool actor_is_aiming_at_target(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming && actor->aiming_mode >= _actor_aim_requested)
	{
		if (actor->aiming_direction_type == _actor_direction_target ||
			(actor->aiming_direction_type == _actor_direction_prop && actor->aiming_prop_ref_index == actor->current_target_prop_ref_index))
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
			(actor->looking_direction_type == _actor_direction_prop && actor->looking_prop_ref_index == actor->current_target_prop_ref_index))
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

// Returns true if the angle between the directions is below the limit given by cosine.
// Supply unit vectors in 3D. In 2D, both horizontal parts must normalize.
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

// Scores how much a prop draws the actor's attention. A perceived or just-lost body gets a higher
// base score while its observation's death timer is below seven seconds. Actors can share this timer.
// For a remembered prop or one being reacquired, only hostility contributes to the base score.
// @retail 0x296600
real actor_score_prop_interest(long actor_index, long prop_ref_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_prop_ref *reference = prop_ref_get(prop_ref_index);
	s_actor_object_observation *state = prop_observation_get_from_ref(reference);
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

	// The base score vanishes if the actor's vehicle index matches the object or its vehicle.
	// Two NONE indices match too. Motion and gunfire can still add points.
	if (reference->object_index == actor->vehicle_index || state->vehicle_index == actor->vehicle_index)
		interest = 0.f;

	// Motion and gunfire count more if the observed unit rides in a vehicle.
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

/* A character's settings for aim and gaze. Horizontal turn (yaw) and vertical tilt (pitch) are in radians, the
   times to hold an idle direction in seconds. The first four angles limit aim and gaze. Yaw is relative
   to the actor's horizontal facing. Pitch is relative to the horizontal plane.
   The four yaw limits say how far an idle direction chosen for the gaze can turn away from the current aim, to
   the right (negative) and to the left (positive). A glance uses the negative limit for both sides. The alert pair
   applies in _activity_alert, the idle pair in every other activity. All eight are stored as positive angles.
   An idle update for the aim draws its timers from the aiming times, one for the gaze from the looking times.
   The alert times apply from k_alert_hazard up. */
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
	real idle_negative_yaw_limit;
	real idle_positive_yaw_limit;
	real alert_negative_yaw_limit;
	real alert_positive_yaw_limit;
	real_bounds idle_looking_time;
	real_bounds idle_aiming_time;
	real_bounds alert_idle_looking_time;
	real_bounds alert_idle_aiming_time;
};

CHECK_SIZE(s_actor_looking_properties, 0x50);
CHECK_OFFSET(s_actor_looking_properties, idle_positive_yaw_limit, 0x24);
CHECK_OFFSET(s_actor_looking_properties, alert_positive_yaw_limit, 0x2c);

// Returns the object as a unit record. The lookup accepts any object type.
// The resolver checks the common object_type field before it reads unit fields.
// Passing the index to a function keeps its load ahead of the object table lookup.
static inline s_unit_record *actor_looking_object_get(long object_index)
{
	return UNIT_RECORD_AT(object_index);
}

// Looks up the limits on the actor's aim and gaze and writes them as cosines. Returns true if it writes all four.
// Without character looking settings it returns false and leaves the outputs alone.
// The last two outputs are for the yaw limits of idle directions. No code reads them.
// Drivers with a character vehicle entry take their aim limit from it. Passengers with a seat
// use the wider side of its yaw range. Only _activity_alert selects the alert yaw limits.
// @retail 0x2973f0
PRIVATE bool actor_get_look_limits(long actor_index, real *looking_cosine, real *aiming_cosine,
	real *negative_yaw_cosine, real *positive_yaw_cosine)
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
				// The parent tag stores its seats as an untyped array of seat definitions.
				s_unit_definition *definition =
					(s_unit_definition *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
				s_unit_seat_definition *seat = &((s_unit_seat_definition *)definition->unit.seats.address)[unit->parent_seat_index];
				real negative_yaw_extent = 0.f - seat->minimum_yaw;
				*aiming_cosine = (real)cos(negative_yaw_extent > seat->maximum_yaw ? negative_yaw_extent : seat->maximum_yaw);
			}
		}

		// The activity selects the yaw limits independently of the seat.
		*looking_cosine = properties->looking_cosine;
		if (actor->activity_mode == _activity_alert)
		{
			*negative_yaw_cosine = (real)cos(properties->alert_negative_yaw_limit);
			*positive_yaw_cosine = (real)cos(properties->alert_positive_yaw_limit);
		}
		else
		{
			*negative_yaw_cosine = (real)cos(properties->idle_negative_yaw_limit);
			*positive_yaw_cosine = (real)cos(properties->idle_positive_yaw_limit);
		}
	}
	return result;
}

// Draws the time in ticks for which an idle direction is held. An aim update sets use_aiming_time, a gaze update clears
// it, each for both the aim and the glance. At k_alert_hazard or above the actor uses the character's alert ranges.
// With extended set, both bounds increase by half. Without settings the duration is always three seconds.
// @retail 0x297c10
PRIVATE long actor_choose_idle_look_duration(long actor_index, bool use_aiming_time, bool extended)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long result = g_game_time_globals->ticks_per_second * k_default_idle_seconds;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (properties)
	{
		real lower, upper;
		if (actor->alert_state >= k_alert_hazard)
		{
			if (use_aiming_time)
			{
				lower = properties->alert_idle_aiming_time.lo;
				upper = properties->alert_idle_aiming_time.hi;
			}
			else
			{
				lower = properties->alert_idle_looking_time.lo;
				upper = properties->alert_idle_looking_time.hi;
			}
		}
		else if (use_aiming_time)
		{
			lower = properties->idle_aiming_time.lo;
			upper = properties->idle_aiming_time.hi;
		}
		else
		{
			lower = properties->idle_looking_time.lo;
			upper = properties->idle_looking_time.hi;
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
		// Only the biped extension of the unit record has this physics mode.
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

// Samples up to ten random directions within the yaw and pitch bounds and returns true if it writes one.
// Each ray is three times the rotated forward vector. A unit vector gives a three-unit ray.
// The first miss wins. If all hit, the largest positive reported hit fraction wins.
// With testing off or no winner, it draws all ten and returns false without writing.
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

	for (short attempt = 0; attempt < k_idle_direction_attempts; ++attempt)
	{
		clear = true;
		dword *seed = &g_random_seeds->deterministic_seed;
		real yaw = random_real_between(seed, __FILE__, __LINE__, yaw_lower, yaw_upper);
		real pitch = random_real_between(seed, __FILE__, __LINE__, pitch_lower, pitch_upper);
		vector3f candidate = *forward;
		vector3d_apply_axis_rotation(&candidate, &pitch_axis, (real)sin(pitch), (real)cos(pitch));
		vector3d_apply_axis_rotation(&candidate, g_real_math_up3d, (real)sin(yaw), (real)cos(yaw));

		// The level trace stops at the first accepted surface along the ray.
		if (test_collision)
		{
			s_collision_trace_buffer collision;
			collision.result.material_type = NONE;
			vector3f ray;
			vector3f_scale(&candidate, k_idle_ray_scale, &ray);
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

	// A hit at the origin alone gives no fallback direction.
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

// Turns a request to aim or look into a unit vector in direction. Returns true if the request yields one.
// The caller supplies a specification even when the requested target may be missing.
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
	s_prop_ref *reference;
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
		// At alert activity, an actor following a path without a vehicle looks along the next leg
		// if there is one and the movement vector is shorter than one unit, even for a direct move.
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
		if (actor->current_target_prop_ref_index == NONE)
			goto done;
		reference = prop_ref_get(actor->current_target_prop_ref_index);
		state = prop_observation_get_from_ref(reference);
		targets_point = true;
		if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
		{
			if (aiming)
			{
				// Aim uses a model marker on the root object or, failing that, the recorded torso.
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

			// Only a player-controlled unit supplies its current viewpoint, possibly from a seat.
			// Other targets keep the sight point recorded at the last observation.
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
			// Aim uses the last sample in world coordinates, or its stored coordinates if conversion fails.
			// Gaze replaces that point with a prediction for a unit or the bounds center for another object.
			path_point_get_world_position(&state->path_position, &point);
			if (!aiming)
				actor_predict_aim_origin(reference->object_index, _aim_origin_standing, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case _actor_direction_prop:
		// An explicit prop can be different from the current firing target.
		// The pool checks the reference index before returning its untyped record.
		reference = (s_prop_ref *)record_pool_lookup(g_prop_references, specification->index);
		if (!reference)
			goto done;
		state = prop_observation_get_from_ref(reference);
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
				actor_predict_aim_origin(reference->object_index, _aim_origin_standing, &point, NULL, NULL, &point);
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
			// The unit view shares the object's type field even for nonunits.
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
				_weapon_barrel_0, &origin, &point, false, direction, NULL, NULL, NULL, NULL);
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

// Saves the requested aim as a direction for steering, in aim-while-moving and aim-to-fire modes, even at rest.
// A path direction without a valid path resets any mode to default and leaves the saved direction
// and flag alone. Otherwise a failed request or any other mode clears the validity flag.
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

// Tells whether the requested aim or gaze fits the character's yaw and pitch limits, with 0.01 radians of slack.
// It also returns true if can_turn_freely is set, the settings are missing, the request fails to resolve or either
// horizontal vector cannot be normalized.
// @retail 0x297a50
PRIVATE bool actor_is_within_look_limits(long actor_index, bool aiming, s_actor_direction_specification *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	s_actor_looking_properties *properties = character_looking_settings_get(actor->character_index);
	if (actor->can_turn_freely)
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
			// The angle uses the first two components of each vector as a planar direction.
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

// Writes a random idle aim or glance and returns true if the ray search picks a direction.
// With use_character_bounds it searches around the level facing, within the character's aim limits.
// Otherwise use_aiming_direction selects a sweep around the current aim.
// With neither set, it picks a glance near the idle aim.
// Vehicle steering scales the character's aim limits and the limits on a glance around idle aim
// to 60 percent. A glance already inside those limits can keep its full range.
// The sweep around current aim is unchanged. Failure writes the facing and returns false.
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
			// A gaze update can replace idle aim around the current aim. The glance itself
			// starts from idle aim, or from the facing if that aim no longer resolves.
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
					// A glance uses only the negative limit, for both sides.
					real *yaw_limits = actor->activity_mode == _activity_alert
						? &properties->alert_negative_yaw_limit : &properties->idle_negative_yaw_limit;
					if (use_aiming_direction)
					{
						// Allow the full asymmetric sweep around the current aim.
						yaw_lower = 0.f - yaw_limits[_yaw_limit_negative];
						yaw_upper = yaw_limits[_yaw_limit_positive];
						pitch_lower = -k_idle_pitch_limit;
						pitch_upper = k_idle_pitch_limit;
					}
					else
					{
						// The planar angle uses the first two components of each horizontal vector.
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

						// Each endpoint has its own limit. If idle aim lies too far outside,
						// the endpoints can cross and the sampler still interpolates between them.
						real yaw_limit = yaw_limits[_yaw_limit_negative] * scale;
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

	// Missing settings and a failed search both give the current facing.
	if (!result)
	{
		specification->type = _actor_direction_vector;
		specification->vector = actor->forward;
	}
	return result;
}

// Looks for a more open direction to face when the way ahead is blocked within 1.25 units. Returns true if it writes
// one. Scores eight directions out to 5 units by clear distance and alignment. Even a blocked
// direction can win. It rotates the original facing but tests against the horizontal facing
// in path coordinates. The winner needs a positive score and a dot product below 0.7.
// Conversion to world coordinates comes last. Failed conversions leave vectors unchanged.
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
				// A path attached to a moving object can change the vector's length through the node's scale.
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
						real angle = (real)turn * k_unit_eighth_turn;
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

					// Only the winner gets the turn test. The dot product includes any change of scale.
					if (best_index != NONE)
					{
						if (k_open_direction_dot_limit > dot3f(&directions[best_index], &forward))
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

// Writes the idle aim or gaze, falling back to the facing, and always returns true.
// An idle aim update can replace both directions before checking timers. Otherwise an expired
// or out-of-range aim resets both directions and timers. A gaze update tests both against gaze
// limits and can also renew the glance alone. While can_turn_freely is set, the limits do not apply.
// @retail 0x2980d0
PRIVATE bool actor_update_idle_direction(long actor_index, bool looking, bool use_aiming_limits, vector3f *direction)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);

	// A successful search sets both directions and requests precise facing, even if the winning ray is blocked.
	if (use_aiming_limits && actor->can_turn_freely && actor->can_update_path &&
		actor_find_open_direction(actor_index, ACTOR_DIRECTION(actor, idle_aiming)))
	{
		actor->idle_aiming_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, true);
		actor->idle_looking_timer = actor_choose_idle_look_duration(actor_index, use_aiming_limits, false);
		*ACTOR_DIRECTION(actor, idle_looking) = *ACTOR_DIRECTION(actor, idle_aiming);
		actor->requires_precise_facing = true;
	}
	else
	{
		// With aiming limits the actor uses the aiming times and can inherit a glance with more than a second left.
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

// Chooses the unit's facing, aim and gaze. Without character looking settings, aim and gaze stay forward.
// For aim, cover takes priority, then a burst at a target unless its direction is ignored,
// then an eligible override, then aim mode. Missing or rejected aim falls back to reference_facing, the
// direction the body should face.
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
	// actor_get_look_limits writes all four cosines on success. Only the aiming cone is tested below.
	real yaw_limit_cosines[k_yaw_limit_count];
	bool ignore_aim_cone = false;
	if (actor_get_look_limits(actor_index, &looking_cosine, &aiming_cosine,
		&yaw_limit_cosines[_yaw_limit_negative], &yaw_limit_cosines[_yaw_limit_positive]))
	{
		vector3f direction;
		bool has_aim_direction = false;

		// Cover rules out the other choices even if the head marker has no usable horizontal facing or is missing.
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
			// During alert movement or retreat, default aim follows movement, including direct moves.
			// The idle check below rules out a new idle aim during that movement.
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

		// A peeking actor keeps its requested aim even if it must stay in the pose.
		// Only a failed cone test prompts an exit request. A free turn skips the test.
		if (has_aim_direction && (actor->can_turn_freely || ignore_aim_cone ||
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
			actor->aiming_direction = actor->reference_facing;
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
				// Gaze follows aim when aiming to fire, when the threat is at least remembered,
				// or when idle glances are blocked, including movement while alert or retreating.
				// At fast notice or higher alertness it also follows an idle aim in use this tick.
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

		// A free turn sets the facing reference from aim before horizontal adjustment.
		if (!using_idle_direction)
			actor_reset_idle_directions(actor_index);
		if (actor->can_turn_freely)
		{
			actor->reference_facing = actor->aiming_direction;
			actor->can_turn_freely = false;
		}
	}

	// Non-flying actors level the reference, falling back to forward if it has no usable horizontal part.
	if (!actor->is_flying)
	{
		actor->reference_facing.k = 0.f;
		if (vector3f_normalize_get_length(&actor->reference_facing) == 0.f)
			actor->reference_facing = actor->forward;
	}
	if (actor->override_ticks > 0 && --actor->override_ticks <= 0)
		actor->override_priority = k_default_override_priority;

	// Only requested modes perch 0 and perch 1 on the base animation identify a side for a turn.
	if (actor->aiming)
	{
		unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && !actor_is_following_path(actor_index) &&
			pose.value == _unit_pose_perch)
		{
			long mode_name, set_name;
			unit_index = actor->unit_index;
			if (unit_animation_get_current_names(unit_index, &mode_name, &set_name))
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
					// The two xy points hold horizontal directions for the angle test.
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
	// When the dialogue timer expires, a valid blend animation starts to fade out on all channels.
	if (actor->dialogue_animation_ticks > 0 && --actor->dialogue_animation_ticks <= 0)
		unit_animation_channel_blend_set(actor->unit_index, NONE, 1.f, k_dialogue_blend_time);

	// actor_apply_unit_controls uses these directions later if the actor controls the unit.
	// Without a point from an override or a gaze request, the saved point and its flag stay untouched.
	actor->output_facing = actor->reference_facing;
	actor->output_aiming = actor->aiming_direction;
	actor->output_looking = actor->looking_direction;
	// The facing flag uses a separate actor lookup to match the original's code.
	s_actor_looking_view *output = actor_looking_get(actor_index);
	if (actor->requires_precise_facing)
		output->unit_action_requests |= (long)k_precise_facing_flag;
	else
		output->unit_action_requests &= ~(long)k_precise_facing_flag;
	if (has_target_point)
	{
		actor->unit_action_requests |= (long)k_look_point_flag;
		actor->output_point = look_point;
	}
	// Below hazard alertness, the unit uses casual aim speed and acceleration.
	actor->output_aiming_mode = actor->alert_state < k_alert_hazard;
}

/* Writes the muzzle position of the unit's current weapon and returns true if it finds one.
   A missing weapon or failed barrel lookup leaves position unchanged and returns false.
   A zero marker name can select the first model node. */
PRIVATE inline bool actor_weapon_position(long unit_index, point3f *position)
{
	// Both the actor and its weapon holder use the unit record's weapon slots.
	s_unit_record *unit = (s_unit_record *)object_get(unit_index);
	short slot = unit->primary_weapon_slot;
	bool result = false;

	if (slot != NONE)
	{
		long weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE)
			result = weapon_barrel_get_position(weapon_index, _weapon_barrel_0, position);
	}
	return result;
}

/* Finds the point an actor aims from. That is the weapon holder's muzzle or, failing that, the unit's
   viewpoint, which can come from its parent. Without a holder it is the unit's own
   muzzle or, failing that, its last recorded head position. */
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
