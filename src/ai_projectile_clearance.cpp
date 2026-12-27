// @flags /O2 /arch:SSE /Gr
// Tells the AI whether a grenade it wants to throw would fly freely through the first 90% of its flight.
#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_projectile_clearance.h"
#include "ai.h"
#include "collision_queries.h"
#include "quaternion_and_segment_math.h"
#include "collision_result.h"
#if GAME_BUILD
#include "campaign_players.h"
#endif

enum { k_height_component = 2 };
#define k_tested_flight_fraction 0.9f
#define k_projectile_step_seconds 0.2f

// Writes the projectile's predicted position after the given time.
// Negative gravity bends the flight downward.
PRIVATE __forceinline void ai_projectile_predict_position(point3f const *origin, vector3f const *velocity,
	real elapsed_time, real gravity, point3f *predicted_position)
{
	real height_change = 0.0f;
	for (long component = 0; component < (long)NUMBEROF(predicted_position->n); ++component)
	{
		if (component == k_height_component)
		{
			// Written this way to match the original's code.
			height_change = ((elapsed_time - 0.0f) * (elapsed_time - 0.0f)) * gravity * 0.5f;
		}
		predicted_position->n[component] = velocity->n[component] * elapsed_time + origin->n[component];
	}
	predicted_position->z = height_change + predicted_position->z;
}

// Checks whether a grenade's flight path is clear, leaving the last tenth of the flight time unchecked.
// The arc is followed in straight steps of at most a fifth of a second. A trace along each step ignores
// ignored_object_index and, when ignore_vehicles is set, all vehicles. Friendly bipeds are tested separately
// along each step, each as a capsule: an upright cylinder with round ends.
// @retail 0x1c9290
bool ai_projectile_path_is_clear(long actor_index, point3f const *origin, vector3f const *velocity,
	real flight_time, real gravity, long ignored_object_index, bool ignore_vehicles)
{
#if GAME_BUILD
	// The collector appends players even when the other bipeds fill the array.
	s_ai_capsule_view capsules[k_maximum_friendly_fire_capsules + MAXIMUM_CAMPAIGN_PLAYERS];
#else
	s_ai_capsule_view capsules[k_maximum_friendly_fire_capsules];
#endif
	short capsule_count = ai_collect_friendly_fire_capsules(actor_index, k_maximum_friendly_fire_capsules, capsules);
	long trace_flags = k_collision_ai_sight_any_hit_mask;
	if (ignore_vehicles)
		trace_flags = k_collision_ai_sight_any_hit_without_vehicles_mask;

	flight_time *= k_tested_flight_fraction;
	point3f position = *origin;
	vector3f current_velocity = *velocity;
	real step_start_time = 0.0f;
	real step_end_time = flight_time < k_projectile_step_seconds ? flight_time : k_projectile_step_seconds;
	bool is_clear;
	do
	{
		s_collision_test_result collision;
		collision.material_type = NONE;
		point3f next_position;
		ai_projectile_predict_position(&position, &current_velocity, step_end_time - step_start_time, gravity, &next_position);
		vector3f trace_vector;
		vector3d_from_points3d(&position, &next_position, &trace_vector);
		is_clear = !collision_trace_line(trace_flags, &position, &trace_vector, ignored_object_index, NONE, &collision);
		if (!is_clear)
			break;

		// The second subtraction, for the capsule test, stands as in the original's code.
		vector3f step_vector;
		vector3d_from_points3d(&position, &next_position, &step_vector);
		for (short capsule_index = 0; capsule_index < capsule_count; ++capsule_index)
			if ((char)segments_are_within_radius(&position, &step_vector, &capsules[capsule_index].center,
					&capsules[capsule_index].axis, capsules[capsule_index].radius))
				return false;

		current_velocity.k += (step_end_time - step_start_time) * gravity;
		position = next_position;
		step_start_time = step_end_time;
		step_end_time += k_projectile_step_seconds;
		if (step_end_time > flight_time)
			step_end_time = flight_time;
	} while (flight_time > step_start_time);
	return is_clear;
}
