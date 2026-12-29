// @flags /O2 /arch:SSE /Gr
/* When an actor in a ranged attack gives up its firing position for another one. */

#include "actor_firing_position_selection.h"
#include "actor_datum.h"
#include "props.h"
#include "actor_firing_position_update.h"
#include "character_tag_accessors.h"
#include "actor_path_movement.h"
#include "actor_path_planning.h"
#include "squad_management.h"
#include "ai_path_locations.h"
#include "actor_behavior_combat.h"
#include "path_node_bindings.h"
#include "actor_props.h"

enum
{
	k_reposition_near_goal_flag = 2,
	k_reposition_in_flight_flag = 4
};

#define k_reposition_path_length 1.0f
#define k_minimum_range_tolerance 0.66f

// Decides whether to change firing positions and returns true unless a search fails after the first arrival.
// Only a non-passenger allowed to update its path can change positions to regain range or a clear shot.
// A blocked shot from the planned destination requests a new position on the next path update.
// A failed search before the first arrival still returns true and sets has_failed_search.
// @retail 0x1af810
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot)
{
	// Keep both pool lookups here so the compiler preserves the order of the loads.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_actor_firing_position_state *attack_state = (s_actor_firing_position_state *)slot->local_variables;
	bool result = true;
	if (actor->can_update_path && !actor->is_passenger)
	{
		s_prop_node_view *prop = (s_prop_node_view *)(g_prop_references->data +
			(actor->current_target_prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view));
		bool should_reposition = false;
		dword *crouch_settings = (dword *)actor_get_character_crouch_settings(actor_index);

		// Two flags in the crouch settings allow a new search with less than one unit of path left or no path.
		// The second applies only in flight and while the movement goal is not _goal_firing_position.
		// Record the claimed position so ordinary scoring skips it. The random fallback clears the history.
		// The history test ignores the mark.
		if (crouch_settings && ((*crouch_settings & k_reposition_near_goal_flag) ||
			actor->is_flying && (*crouch_settings & k_reposition_in_flight_flag) && actor->goal_type != _goal_firing_position) &&
			(!actor_is_following_path(actor_index) || k_reposition_path_length > actor_get_remaining_path_length(actor_index)))
		{
			should_reposition = true;
			if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
				actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		}

		// Honor a pending request before checking whether the current path can restore range.
		if (attack_state->needs_new_position)
			should_reposition = true;
		else if (!should_reposition)
		{
			s_actor_creation_definition *general_settings;
			// A biped or vehicle can be flying even when the character lacks the flying flag.
			if (actor->is_flying && (general_settings = character_general_settings_get(actor->character_index)) &&
				!(general_settings->flags & k_character_flying_flag) && !actor_is_following_path(actor_index))
				should_reposition = true;
			else
			{
				real maximum_range;
				real minimum_range;
				if (actor_lookup_engagement_limits(actor_index, (long *)&minimum_range, (long *)&maximum_range))
				{
					s_actor_object_observation *target_state = prop_observation_get_from_ref((s_prop_ref *)prop);
					real destination_distance = 0.0f;
					bool has_destination = false;
					/* Allow the actor to close to 66 percent of minimum range. A destination strictly
					   between this limit and maximum range can already correct a range problem. */
					minimum_range *= k_minimum_range_tolerance;
					if (actor_is_following_path(actor_index))
					{
						destination_distance = path_point_world_distance(&actor->destination, &target_state->position);
						has_destination = true;
					}
					if (prop->distance > maximum_range)
					{
						if (!has_destination || !(maximum_range > destination_distance) || !(destination_distance > minimum_range))
							should_reposition = true;
					}
					// Accept a close target if the chosen firing position was already inside minimum range.
					else if (!attack_state->is_inside_minimum_range && minimum_range > prop->distance)
					{
						if (has_destination)
						{
							if (!(maximum_range > destination_distance) || !(destination_distance > minimum_range))
								should_reposition = true;
						}
						else
						{
							/* Without a path, search again if the target approaches or tracking is missing. */
							s_prop_tracking_view *target_view = prop_view_get_from_ref((s_prop_ref *)prop);
							if (!target_view || target_view->is_approaching)
								should_reposition = true;
						}
					}
				}

				if (!should_reposition)
				{
					// The obstruction result is stored as a byte to match the original's code.
					*(byte *)&should_reposition = (byte)actor_has_obstructed_fire(actor_index);
					if (!should_reposition)
					{
						actor_update_path_location(actor_index);
						prop_update_path_location(actor->current_target_prop_ref_index);
						s_actor_object_observation *updated_state = prop_observation_get_from_ref((s_prop_ref *)prop);
						/* A path node binding ties a point to a moving part of an object, such as a lift.
						   Search again if the actor and the target have different bindings, even if only one moves with
						   an object. */
						should_reposition = actor->path_location.point.binding_index != updated_state->binding_index;
					}
				}
			}
		}

		/* Low visibility can clear the movement goal even when no new search is due. */
		if (!actor->has_reached_firing_position && prop->visual_detection_level < _detection_clear)
			actor_reset_movement_goal(actor_index);
		if (should_reposition)
		{
			result = actor_choose_firing_position(actor_index, attack_state);
		}
		else if (actor_is_following_path(actor_index))
		{
			// A blocked shot from the destination schedules another search for the next path update.
			point3f destination;
			path_point_get_world_position(&actor->destination, &destination);
			if ((short)actor_rate_line_of_fire(actor_index, actor->current_target_prop_ref_index, &destination, _aim_origin_standing) > 0)
				attack_state->needs_new_position = true;
		}
		else if (!actor_is_following_path(actor_index) && prop->state >= _prop_perceived && prop->state <= _prop_just_lost &&
			!actor->is_flying && !actor->is_moving)
		{
			// At rest, suppress crouching if a near-ground or crouched line of fire is blocked.
			s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
			long aim_mode = _aim_origin_near_ground;
			if (weapon && (weapon->flags_low & k_weapon_crouch_at_rest_flag))
				aim_mode = _aim_origin_crouching;
			attack_state->suppresses_crouch = (short)actor_rate_line_of_fire(
				actor_index, actor->current_target_prop_ref_index, &actor->position, aim_mode) > 0;
		}
	}
	return result;
}
