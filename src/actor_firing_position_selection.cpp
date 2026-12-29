// @flags /O2 /arch:SSE /Gr
/* How an actor in a ranged attack chooses its firing position: the search, the pose at a position with
   cover, and the check whether the target can be reached from there. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "ai_actor.h"
#include "props.h"
#include "actor_shared_records.h"
#include "firing_position_ownership.h"
#include "actor_firing_position_selection.h"
#include "character_tag_accessors.h"
#include "actor_behavior_take_cover.h"
#include "actor_movement_goals.h"
#include "actor_threat_assessment.h"
#include "path_node_bindings.h"
#include "actor_unit_management.h"
#include "ai.h"

enum
{
	k_combat_preferred_flags = 2,
	k_allow_perches_flag = 1
};

#define k_position_change_seconds 5.0f

// Searches for a firing position and returns true unless the search comes up empty after an earlier arrival.
// The actor tries a cover pose when available and otherwise adopts the position directly.
// A pose that fits but has no path rules out the candidate and still returns true.
// An empty search before the first arrival sets has_failed_search for the behavior to act on.
// @retail 0x1af160
bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state)
{
	s_actor_view *actor = actor_get(actor_index);
	// The prop reference links the actor to its observations of the target.
	s_prop_node_view *prop = prop_node_get(actor->current_target_prop_ref_index);
	s_actor_object_observation *target_state = prop_observation_get_from_ref((s_prop_ref *)prop);
	s_reference previous_position = actor->claimed_firing_position;
	// The first 32 bits of the crouch settings hold the perch permission.
	dword *crouch_settings = (dword *)actor_get_character_crouch_settings(actor_index);
	/* The flags of the state are cleared through this local to match the original's code. */
	bool has_cover_markers = false;
	state->needs_new_position = has_cover_markers;
	state->has_cover_goal = has_cover_markers;
	state->was_pose_requested = has_cover_markers;
	state->cover_pose_type = has_cover_markers;
	state->is_inside_minimum_range = has_cover_markers;
	bool result = true;

	s_object_marker cover_markers[k_dynamic_firing_point_limit];
	short marker_types[k_dynamic_firing_point_limit];
	if (!actor->is_awaiting_squad && actor->has_reached_firing_position)
		has_cover_markers = actor_collect_object_cover_positions(actor_index, &target_state->position, cover_markers, marker_types);

	// Prefer matching usage flags; fall back to a reusable claim or a random candidate.
	s_firing_position_search search;
	memset(&search, 0, sizeof(search));
	search.type = _firing_position_search_combat;
	search.preferred_flags = k_combat_preferred_flags;
	search.uses_flag_bonus = true;
	search.allows_perches = crouch_settings && (*crouch_settings & k_allow_perches_flag);
	s_object_marker *usable_markers = has_cover_markers ? cover_markers : NULL;
	search.cover_markers = usable_markers;
	byte *scratch = ai_scratch_buffer_get();
	s_firing_position_candidate_view candidate;
	long previous_owner;
	bool path_found;
	s_reference chosen_position = firing_position_search_with_fallback(&search, actor_index,
		&candidate, &previous_owner, scratch, &path_found);

	// Before the first arrival, a failed search sends the next evaluation to hold position.
	if (REFERENCE_EQUAL(chosen_position, g_firing_position_none))
	{
		if (!actor->has_reached_firing_position)
		{
			state->position_change_ticks = 0;
			state->has_failed_search = true;
		}
		else
		{
			actor_get(actor_index)->can_update_path = false;
			result = false;
		}
	}
	else
	{
		// A pose that fits but has no path rules out using this position without cover.
		bool has_fitting_pose = false;
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(chosen_position);
		bool has_pose_goal = false;
		if (candidate.cover_side != _cover_side_none &&
			position_definition->sector_index != NONE && position_definition->sector_index != k_pathfinding_invalid_index)
		{
			has_pose_goal = actor_set_cover_pose_goal(&candidate, actor_index, chosen_position,
				usable_markers, true, &state->point, &state->cover_facing,
				&state->cover_pose_type, &has_fitting_pose);
			if (has_pose_goal)
			{
				state->has_cover_goal = true;
				state->was_pose_requested = false;
			}
			else if (has_fitting_pose)
				chosen_position = g_firing_position_none;
		}
		if (!has_fitting_pose && !has_pose_goal)
			chosen_position = actor_adopt_firing_position(actor_index, chosen_position, previous_owner, scratch, path_found, true);

		if (!REFERENCE_EQUAL(chosen_position, previous_position))
		{
			// Store five seconds in ticks. No code reads this timer.
			// Equal bounds still advance the random seed.
			long change_ticks = real_to_long(random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
				k_position_change_seconds, k_position_change_seconds) * g_game_time_globals->ticks_per_second);
			state->position_change_ticks = (short)change_ticks;
		}
		if (!REFERENCE_EQUAL(chosen_position, g_firing_position_none))
		{
			state->movement_goal_reset_ticks = 0;
			actor->can_pass_through = true;
			real minimum_range;
			long maximum_range;
			/* Check minimum range from the position definition, even when a cover pose shifts the goal.
			   The lookup writes the bits of each real through a long pointer. */
			if (actor_lookup_engagement_limits(actor_index, (long *)&minimum_range, &maximum_range) &&
				minimum_range > path_point_world_distance(&position_definition->point, &target_state->position))
				state->is_inside_minimum_range = true;
		}

		// Mark the target unreachable only if it is out of weapon range both here and at any
		// position retained by the search. Updating that mark also recalculates the target score.
		long weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			bool is_unreachable = true;
			s_character_weapon_settings *weapon_settings = (s_character_weapon_settings *)
				actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
			if (weapon_settings)
			{
				if (weapon_settings->maximum_firing_range > prop->distance)
					is_unreachable = false;
				else if (!REFERENCE_EQUAL(chosen_position, g_firing_position_none))
				{
					vector3f to_target;
					vector3d_from_points3d(&candidate.position, &prop_observation_get_from_ref((s_prop_ref *)prop)->position, &to_target);
					if (length_sq3f(&to_target) < weapon_settings->maximum_firing_range * weapon_settings->maximum_firing_range)
						is_unreachable = false;
				}
				prop_mark_unreachable(actor->current_target_prop_ref_index, actor_index, is_unreachable);
			}
		}
	}
	ai_scratch_buffer_release(scratch);
	return result;
}
