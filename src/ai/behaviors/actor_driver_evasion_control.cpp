// @flags /O2 /arch:SSE /Gr
// Evasive driving controls for a strafing vehicle avoiding a hazard.

#include "base_definitions.h"
#include "ai_actor.h"
#include "path_sector_traces.h"
#include "actor_driver_evasion_control.h"
#include "vector_magnitudes.h"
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

// Inlining is off and the sum of squares spans the store to has_direct_movement to match the original's code.
#pragma inline_depth(0)

// Steers a strafing vehicle away from a hazard. Compares the driver's predicted position half a second
// ahead with the hazard's current position.
// Steers away from slow hazards. For a fast hazard, the driver steers sideways toward the side of
// the hazard's path where the driver expects to be. The driver reverses that choice if the
// pathfinding check cannot trace a route across walkable ground.
// Aims along the escape direction and requests boost once facing that way. Requests fire if the
// current target is tracked at threat level _threat_perceived or higher.
// @retail 0x1a9760
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot)
{
	// With inlining disabled, the actor lookup is written out here to match the original's code.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_tracking_view *target = prop_view_get_by_index(actor->current_target_prop_ref_index);
		if (target && target->threat_level >= _threat_perceived)
			actor->wants_to_fire = true;
	}

	// Compare the driver's predicted position with the hazard's current position.
	// direction holds the hazard's velocity here. Further down it becomes the escape direction.
	vector3f direction = actor->hazard_velocity;
	vector3f predicted_driver_offset;
	vector3f hazard_direction;
	vector3f const *facing = &actor->forward;
	double partial_speed_squared = direction.i * direction.i + direction.k * direction.k;
	double &speed_squared = partial_speed_squared;
	actor->has_direct_movement = true;
	for (long component = 0; component < (long)NUMBEROF(predicted_driver_offset.n); ++component)
		predicted_driver_offset.n[component] = (actor->position.n[component] +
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

	// Turn the hazard's horizontal heading left by a quarter turn. Keep its vertical component
	// for both side tests, then steer horizontally toward the driver's predicted side.
	if (hazard_speed > k_crossing_speed_threshold)
	{
		vector3f side_axis;
		side_axis.i = 0.0f - hazard_direction.j;
		side_axis.j = hazard_direction.i;
		side_axis.k = hazard_direction.k;
		real side_offset = (predicted_driver_offset.j * side_axis.j + predicted_driver_offset.k * side_axis.k) + predicted_driver_offset.i * side_axis.i;
		if (side_offset > 0.0f)
			direction = side_axis;
		else
		{
			direction.i = side_axis.i * -1.0f;
			direction.j = side_axis.j * -1.0f;
		}

		// Project the driver's current offset from the hazard onto side_axis, aligned to side_offset.
		vector3f delta;
		delta.i = actor->position.x - actor->hazard_position.x;
		delta.j = actor->position.y - actor->hazard_position.y;
		delta.k = actor->position.z - actor->hazard_position.z;
		real evade_distance = (delta.k * side_axis.k + delta.j * side_axis.j) + delta.i * side_axis.i;
		if (evade_distance * side_offset < 0.0f)
			evade_distance *= -1.0f;
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
		evade_distance += actor->hazard_radius;
		/* The trace distance keeps its sign with a minimum magnitude of 1.5. Zero becomes -1.5.
		   With a negative distance the sector trace ends as clear at the first edge it crosses, even a
		   blocked one. The check below then finds no blockage and the driver keeps its side. */
		if (evade_distance > 0.0f)
		{
			if (!(evade_distance > k_minimum_evasion_trace))
				evade_distance = k_minimum_evasion_trace;
		}
		else if (evade_distance > -k_minimum_evasion_trace)
			evade_distance = -k_minimum_evasion_trace;

		// Reverse if the sector trace is blocked or fails to find a sector.
		s_path_trace_result trace;
		if (!actor_can_evade_along_direction(actor_index, &direction.xy, evade_distance, 0.0f, NULL, &trace))
		{
			direction.i *= -1.0f;
			direction.j *= -1.0f;
			direction.k *= -1.0f;
		}
	}
	else
	{
		direction = predicted_driver_offset;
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
