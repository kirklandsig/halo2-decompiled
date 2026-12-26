// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "ai_actor.h"
#include "path_sector_traces.h"
#include "actor_driver_evasion_control.h"
#include "render_light_setup.h"
#include "actor_path_maneuvers.h"
#include "actor_state_and_controls.h"
#include "actor_behavior.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "bitstream_vectors.h"

#define k_evasion_prediction_seconds 0.5f
#define k_crossing_speed_threshold 1.5f
#define k_minimum_evasion_trace 1.5f
#define k_evasion_movement_scale 10.0f
#define k_evasion_boost_cosine 0.8f
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* Inlining is off and the sum of squares spans the store to has_direct_movement to match the
   original's code. */
#pragma inline_depth(0)
// Steer away from slow hazards and across the path of fast ones.
// @retail 0x1a9760
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot)
{
	// Keep the actor lookup here while inlining is off.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	if (actor->prop_ref_index != NONE)
	{
		s_prop_tracking_view *target = prop_view_get_by_index(actor->prop_ref_index);
		if (target && target->threat_level >= _threat_perceived)
			actor->wants_to_fire = true;
	}

	// Compare the driver's predicted position with the hazard's current position.
	vector3f direction = actor->hazard_velocity;
	vector3f hazard_offset;
	vector3f hazard_direction;
	vector3f const *facing = &actor->forward;
	double partial_speed_squared = direction.i * direction.i + direction.k * direction.k;
	double &speed_squared = partial_speed_squared;
	actor->has_direct_movement = true;
	for (long component = 0; component < (long)NUMBEROF(hazard_offset.n); ++component)
		hazard_offset.n[component] = (actor->position.n[component] +
			actor->velocity.n[component] * k_evasion_prediction_seconds) - actor->hazard_position.n[component];
	speed_squared += direction.j * direction.j;
	real hazard_speed = (real)sqrt(speed_squared);
	if (!((real)fabs((double)hazard_speed) < k_real_epsilon))
	{
		real inverse_speed = 1.0f / hazard_speed;
		hazard_direction.i = inverse_speed * direction.i;
		hazard_direction.j = inverse_speed * direction.j;
		hazard_direction.k = direction.k * inverse_speed;
	}
	else
		hazard_speed = 0.0f;

	// Choose the side the driver will be on when it reaches the predicted position.
	if (hazard_speed > k_crossing_speed_threshold)
	{
		vector3f perpendicular;
		perpendicular.i = 0.0f - hazard_direction.j;
		perpendicular.j = hazard_direction.i;
		perpendicular.k = hazard_direction.k;
		real side_offset = (hazard_offset.j * perpendicular.j + hazard_offset.k * perpendicular.k) + hazard_offset.i * perpendicular.i;
		if (side_offset > 0.0f)
			direction = perpendicular;
		else
		{
			direction.i = perpendicular.i * -1.0f;
			direction.j = perpendicular.j * -1.0f;
		}

		// Measure the signed clearance from the driver's current position.
		vector3f delta;
		delta.i = actor->position.x - actor->hazard_position.x;
		delta.j = actor->position.y - actor->hazard_position.y;
		delta.k = actor->position.z - actor->hazard_position.z;
		real evade_distance = (delta.k * perpendicular.k + delta.j * perpendicular.j) + delta.i * perpendicular.i;
		if (evade_distance * side_offset < 0.0f)
			evade_distance *= -1.0f;
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
		evade_distance += actor->hazard_radius;
		// Trace the other way for a negative distance. Zero takes the negative minimum.
		if (evade_distance > 0.0f)
		{
			if (!(evade_distance > k_minimum_evasion_trace))
				evade_distance = k_minimum_evasion_trace;
		}
		else if (evade_distance > -k_minimum_evasion_trace)
			evade_distance = -k_minimum_evasion_trace;

		// Reverse the steering direction when the chosen side is blocked.
		s_path_trace_result trace;
		if (!actor_can_evade_along_direction(actor_index, (point2f const *)&direction, evade_distance, 0.0f, NULL, &trace))
		{
			direction.i *= -1.0f;
			direction.j *= -1.0f;
			direction.k *= -1.0f;
		}
	}
	else
	{
		direction = hazard_offset;
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
	}

	// Aim along the escape route and boost once the driver faces that way.
	vector3f *scaled_direction = &actor->direct_movement_vector;
	scaled_direction->i = direction.i * k_evasion_movement_scale;
	scaled_direction->j = direction.j * k_evasion_movement_scale;
	scaled_direction->k = direction.k * k_evasion_movement_scale;
	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_vector;
	actor->aiming_target.vector = direction;
	real alignment = facing->j * direction.j;
	alignment += facing->k * direction.k;
	alignment += facing->i * direction.i;
	if (alignment > k_evasion_boost_cosine)
		actor_set_boost(actor_index, true);
}
#pragma inline_depth(255)
