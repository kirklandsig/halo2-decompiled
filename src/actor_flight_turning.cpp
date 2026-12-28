// @flags /O2 /arch:SSE /Gr
// Flying actors turn toward a desired direction within the character's limits for the vehicle.
// Actors that can hover can choose a facing independently of their direction of travel.

#include "angles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "sound_playback.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "actor_flight_turning.h"
#include "vector_angle_and_perpendicular.h"
#include "effects.h"

#define k_default_turn_change k_radians_per_turn
#define k_minimum_heading_length 0.0001f

// Normalize the horizontal heading and return its original horizontal length.
// Discard the vertical component. Return zero for a heading too short to normalize.
// Keep the two reciprocals separate for the original compiler.
PRIVATE __forceinline real actor_flight_normalize_heading(vector3f *heading)
{
	heading->k = 0.0f;
	real heading_length = (real)sqrt(heading->i * heading->i + heading->j * heading->j);
	if (!(k_minimum_heading_length > fabs(heading_length)))
	{
		heading->i = (1.0f / heading_length) * heading->i;
		real inverse_length = 1.0f / heading_length;
		heading->j *= inverse_length;
		heading->k *= inverse_length;
		return heading_length;
	}
	return 0.0f;
}

// Direct actor member access changes register allocation in the turn calculation.
#define FLIGHT_FIELD(type, member) (*(type *)((byte *)actor + (long)offsetof(s_actor_view, member)))

// Turns toward the desired direction within the vehicle's limits on yaw, pitch and their change per tick.
// Yaw and pitch are the angles of the turn away from current_facing, not the attitude of the vehicle.
// Their change is the difference from the angles of the tick before.
// Angles in the tag are degrees. The actor keeps yaw and pitch in radians.
// If either direction has no horizontal heading, the actor keeps its own facing.
// @retail 0x29b2e0
void actor_flight_turn_toward(long actor_index, long object_index, vector3f const *current_facing,
	vector3f const *desired_direction, real turn_scale, vector3f *facing_out)
{
	s_actor_view *actor = DATUM(g_actors, s_actor_view, actor_index);
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_DATUM_AT(object_index);
	s_character_vehicle_entry const *limits = actor_get_character_vehicle_entry(actor_index, object->definition_index);

	// Measure pitch from the horizontal projection of each direction.
	vector3f facing = *desired_direction;
	facing.k = 0.0f;
	real desired_length = normalize3d(&facing);
	vector2f planar_facing = { current_facing->i, current_facing->j };
	vector3f level_facing = *current_facing;
	level_facing.k = 0.0f;
	if (normalize3d(&level_facing) == 0.0f)
		level_facing = *current_facing;
	real yaw;
	real pitch;
	if (desired_length > 0.0f && normalize2d_fast(&planar_facing) != 0.0f)
	{
		yaw = vector2f_signed_angle_between(&planar_facing, (vector2f const *)&facing);
		if (limits->yaw_scale > 0.0f)
			yaw *= limits->yaw_scale;
		real desired_pitch = vector3f_angle_between(&facing, desired_direction);
		if (desired_direction->k < 0.0f)
			desired_pitch = -desired_pitch;
		real current_pitch = vector3f_angle_between(current_facing, &level_facing);
		if (current_facing->k < 0.0f)
			current_pitch = -current_pitch;
		pitch = desired_pitch - current_pitch;

		// The vehicle uses its yaw limits for pitch as well.
		real maximum_angle = limits->maximum_yaw > 0.0f ? limits->maximum_yaw * k_radians_per_degree : k_half_pi;
		yaw = CLAMP_TO_RANGE(yaw, -maximum_angle, maximum_angle);
		pitch = CLAMP_TO_RANGE(pitch, -maximum_angle, maximum_angle);

		// Scale the change limit when starting or tightening a turn.
		// A change against the previous turn gets the full limit, even on a reversal.
		real yaw_delta = yaw - FLIGHT_FIELD(real, previous_flight_yaw);
		real yaw_limit = k_default_turn_change;
		if (limits->maximum_yaw_change > 0.0f)
			yaw_limit = limits->maximum_yaw_change * k_radians_per_degree;
		if (!(0.0f > FLIGHT_FIELD(real, previous_flight_yaw) * yaw_delta))
		{
			yaw_limit *= turn_scale;
			yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
		}
		else
			yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
		yaw = yaw_delta + FLIGHT_FIELD(real, previous_flight_yaw);

		real pitch_delta = pitch - FLIGHT_FIELD(real, previous_flight_pitch);
		real pitch_limit = k_default_turn_change;
		if (limits->maximum_yaw_change > 0.0f)
			pitch_limit = limits->maximum_yaw_change * k_radians_per_degree;
		if (!(0.0f > FLIGHT_FIELD(real, previous_flight_pitch) * pitch_delta))
		{
			pitch_limit *= turn_scale;
			pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
		}
		else
			pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
		pitch = (real)(pitch_delta + FLIGHT_FIELD(real, previous_flight_pitch));

		// Apply yaw about world up and pitch about the object's right axis.
		/* Reusing facing for the result matches the original's code. */
		facing = *current_facing;
		real sine = (real)sin(yaw);
		real cosine = (real)cos(yaw);
		vector3f_rotate_about_axis(&facing, g_real_math_up3d, sine, cosine);
		vector3f const *up = &object->up;
		vector3f right_axis;
		cross3f(&object->forward, up, &right_axis);
		vector3f_rotate_about_axis(&facing, &right_axis, (real)sin(pitch), (real)cos(pitch));
	}
	else
	{
		facing = FLIGHT_FIELD(vector3f, forward);
		yaw = 0.0f;
		pitch = 0.0f;
	}
	FLIGHT_FIELD(real, flight_yaw) = yaw;
	FLIGHT_FIELD(real, flight_pitch) = pitch;
	*facing_out = facing;
}

#undef FLIGHT_FIELD

// Turns toward a level heading chosen from the goal's facing, the movement aim or the caller's fallback,
// in that order. With no usable horizontal heading, it turns toward the actor's own facing.
// @retail 0x29b990
void actor_flight_choose_facing(long actor_index, long object_index, vector3f const *current_facing,
	vector3f const *fallback_direction, vector3f *facing_out)
{
	s_actor_view *actor = actor_get(actor_index);
	vector3f heading;
	if (actor->has_facing_override)
		heading = actor->goal_facing;
	else if (actor->movement_aiming_valid)
		heading = actor->movement_aiming_direction;
	else if (fallback_direction)
		heading = *fallback_direction;
	else
		heading = actor->forward;
	if (actor_flight_normalize_heading(&heading) == 0.0f)
		heading = actor->forward;
	actor_flight_turn_toward(actor_index, object_index, current_facing, &heading, 1.0f, facing_out);
}
