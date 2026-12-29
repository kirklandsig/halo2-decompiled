// @flags /O2 /arch:SSE /Gr
/* An actor on foot can dive away from a projectile, a moving vehicle or a driverless vehicle with pending
   damage. A unit hazard never prompts a dive because actor_consider_unit_hazard leaves its prop reference
   at zero. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "props.h"
#include "actor_behavior_dive_trigger.h"
#include "actor_unit_availability.h"
#include "quaternion_and_segment_math.h"
#include "actor_behavior_evasion.h"
#include "actor_dive_direction.h"
#include "character_tag_accessors.h"
#include "random_fraction.h"

enum { _dialogue_dive = 0x24 };

#define k_no_predicted_impact k_real_max
#define k_urgent_vehicle_impact_seconds 1.0f
#define k_urgent_unit_seconds 1.0f
#define k_urgent_explosion_seconds 0.66f
#define k_imminent_impact_seconds 0.25f

// Tries to make an actor on foot dive out of the path of a hazard that is not attached to the actor.
// When the actor picks a hazard, actor_set_dive_eligibility sets can_dive only if the prop references match.
// For hostile or unassigned projectiles and moving vehicles, it uses the character's dive chance.
// Urgency can justify a dive that leaves the actor in danger. A successful dive request prompts a callout
// request and returns no replacement behavior unless it proposes a retreat.
// @retail 0x1a8c30
short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot)
{
	// The volatile result and the overwritten first value of is_in_path match the original's code.
	volatile short result = g_actor_behavior_result_none;
	// Keep both pool lookups written out for the original compiler. The hazard index names
	// the actor's own reference to the hazard, which can outlast a sighting.
	s_actor_view *actor = (s_actor_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	if (actor->hazard_type == _hazard_none ||
		((s_prop_node_view *)g_prop_references->data)
			[actor->hazard_prop_ref_index & k_record_pool_index_mask].state < _prop_perceived ||
		actor->is_hazard_attached)
		return (short)result;
	real reaction_range = actor->hazard_bounds_radius + k_hazard_reaction_margin;
	if (actor->hazard_midpoint_distance_squared > reaction_range * reaction_range ||
		actor_has_uninterruptible_animation(actor_index) || actor->unit_index == NONE)
		return (short)result;

	// actor_check_threat_path repeats the distance test and overwrites is_in_path.
	// It also rules out hazards moving away fast enough.
	vector3f hazard_path;
	point3f *hazard_start = &actor->hazard_position;
	hazard_path.i = actor->predicted_hazard_position.x - hazard_start->x;
	hazard_path.j = actor->predicted_hazard_position.y - hazard_start->y;
	hazard_path.k = actor->predicted_hazard_position.z - hazard_start->z;
	real danger_radius = actor->hazard_radius;
	real path_distance_squared = point_to_segment_distance_squared(&actor->position, hazard_start, &hazard_path);
	bool is_in_path = path_distance_squared < danger_radius * danger_radius;
	actor_check_threat_path(actor_index, 0.0f, NULL, &is_in_path, NULL);
	if (is_in_path)
	{
		// Moving vehicles use time to impact. Other hazards must already overlap the actor
		// and have little time remaining on their own timer.
		bool is_urgent = false;
		// The ray test returns a multiple of the predicted displacement, zero for an overlap.
		real seconds_to_impact = ray_get_sphere_entry(&actor->hazard_position, &hazard_path,
			&actor->position, actor->hazard_radius);
		if (seconds_to_impact < k_no_predicted_impact)
			seconds_to_impact *= k_hazard_prediction_seconds;
		switch (actor->hazard_type)
		{
		case _hazard_projectile:
			if (seconds_to_impact <= 0.0f && actor->hazard_ticks != NONE &&
				k_urgent_explosion_seconds > (real)actor->hazard_ticks * g_game_time_globals->seconds_per_tick)
				is_urgent = true;
			break;
		case _hazard_damaged_vehicle:
			if (seconds_to_impact <= 0.0f && actor->hazard_ticks != NONE &&
				k_urgent_explosion_seconds > (real)actor->hazard_ticks * g_game_time_globals->seconds_per_tick)
				is_urgent = true;
			break;
		case _hazard_unit:
			if (seconds_to_impact <= 0.0f && actor->hazard_ticks != NONE &&
				k_urgent_unit_seconds > (real)actor->hazard_ticks * g_game_time_globals->seconds_per_tick)
				is_urgent = true;
			break;
		case _hazard_moving_vehicle:
			if (k_urgent_vehicle_impact_seconds > seconds_to_impact)
				is_urgent = true;
			break;
		}

		// The side selector writes only the low short of this stack slot.
		long dive_side;
		real dive_distance;
		point2f dive_heading;
		bool is_over_drop;
		bool has_useful_landing = actor_choose_dive_side(actor_index, (short *)&dive_side, &dive_distance, &dive_heading, &is_over_drop);
		if ((short)dive_side != NONE && actor->can_dive && actor->vehicle_index == NONE)
		{
			// Without urgency, moving vehicles never prompt a dive, a unit must already overlap the actor, and
			// projectiles or damaged vehicles must be under 0.25 seconds from impact. The dive must clear
			// the path or beat the other side; actor_choose_dive_side allows no drop, so is_over_drop stays false.
			bool is_worthwhile = false;
			switch (actor->hazard_type)
			{
			case _hazard_projectile:
			case _hazard_damaged_vehicle:
				is_worthwhile = (has_useful_landing || is_over_drop) && k_imminent_impact_seconds > seconds_to_impact;
				break;
			case _hazard_unit:
				if ((has_useful_landing || is_over_drop) && seconds_to_impact <= 0.0f)
					is_worthwhile = true;
				break;
			case _hazard_moving_vehicle:
				break;
			default:
				goto local_done;
			}

			// Only call out and consider retreat after the animation request succeeds.
			if ((is_worthwhile || is_urgent) &&
				actor_try_dive_animation(actor_index, &dive_heading, (short)dive_side, dive_distance, 0.0f))
			{
				s_character_evade_settings *evasion_settings =
					(s_character_evade_settings *)actor_get_character_evasion_settings(actor_index);
				ai_dialogue_request_actor_line(_dialogue_dive, actor_index, NULL, NONE, NONE);
				if (evasion_settings && evasion_settings->retreat_chance > 0.0f &&
					evasion_settings->retreat_chance > random_draw_fraction(&g_random_seeds->deterministic_seed))
					result = _behavior_retreat_group;
			}
		}
	}
local_done:
	return (short)result;
}
