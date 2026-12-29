// @flags /O2 /arch:SSE /Gr
// Actors search for a lost target, share a history of areas checked and can return to a firing position.
// An area groups some of the firing positions, the places to fight from, in one zone of the level.
// Each actor keeps its timers in a behavior slot. Its tracking record says whether the search is over.
// Start at actor_behavior_target_search_choose to see how the search cycles through its children.
// One child, actor_behavior_request_support_trigger, asks a nearby searcher for covering fire.
// The functions that begin with prop_search_ keep the shared history. The after-search behavior is the way back to a
// firing position.

#include "base_definitions.h"
#include "actor_behavior.h"
#include "object_script_values.h"
#include "actor_path_movement.h"
#include "props.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include <string.h>
#include "actor_behavior_target_search.h"
#include "actor_behavior_follow_leader.h"
#include "character_tag_accessors.h"
#include "ai_clumps.h"
#include "actor_props.h"
#include "actor_behavior_choice.h"
#include "ai.h"
#include "actor_behavior_command_script.h"

enum
{
	_dialogue_announce_search = 0x2c,
	k_after_search_states = 0x47f // Alert states 0 through 6 on foot.
};

#define k_minimum_search_callout_seconds 2.0f

short __stdcall actor_behavior_target_search_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot);

// Gives the search high priority when the tracking record shows an unfinished search
// and the actor either remembers the target or is reacquiring it. Otherwise returns zero.
// @retail 0x1b5a20
short __stdcall actor_behavior_target_search_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->state >= _prop_remembered && !view->is_search_complete)
			result = k_actor_priority_high;
	}
	return result;
}

// Decides whether to go on searching, return to a firing position or stop.
// A timeout or a child can finish the search. The actor can then return to a firing
// position if that behavior is enabled. The actor requests the search announcement
// only on the scheduled tick and with the approval of its clump, the group of nearby
// actors on its team.
// @retail 0x1b5aa0
short __stdcall actor_behavior_target_search_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		if (node->state >= _prop_remembered)
		{
			s_prop_view_fields *view = prop_node_view(node);
			if (view && !view->is_search_complete)
			{
				s_target_search_slot *state = (s_target_search_slot *)slot;
				if (state->start_time + state->duration_ticks < g_game_time_globals->game_time)
				{
					prop_search_finish(actor->current_target_prop_ref_index, _search_timeout, actor_index);
				}
				else
				{
					if (state->callout_delay_ticks != NONE &&
						state->start_time + state->callout_delay_ticks == g_game_time_globals->game_time &&
						clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
						ai_dialogue_request_actor_line(_dialogue_announce_search, actor_index, NULL, node->object_index, NONE);
					result = g_actor_behavior_result_continue;
				}
			}
			// The timeout above can finish the search. Keep the full handler test here for the original
			// compiler. This test assumes the target still has a tracking view.
			if (view->is_search_complete &&
				g_actor_behavior_handler_table[_behavior_after_search]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
				(g_actor_behavior_handler_table[_behavior_after_search]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
				(bool)((g_actor_behavior_allowed_types[_behavior_after_search >> k_behavior_type_word_shift] >>
					(_behavior_after_search & k_behavior_type_bit_mask)) & 1))
				result = _behavior_after_search;
		}
	}
	return result;
}

// Starts the search, sets its duration and always returns true.
// A sighting in the current tracking record also schedules a callout.
// @retail 0x1b5c00
bool __stdcall actor_behavior_target_search_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_target_search_slot *state = (s_target_search_slot *)slot;
	real duration_seconds = k_default_investigation_seconds;
	s_character_tracking_settings *settings = (s_character_tracking_settings *)actor_get_character_tracking_settings(
		actor_index);

	if (settings)
		duration_seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
			settings->minimum_time, settings->maximum_time);
	state->duration_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * duration_seconds);
	state->start_time = g_game_time_globals->game_time;
	// The search clears this slot flag but never tests it.
	state->unused_search_flag = false;
	state->prop_ref_index = NONE;
	actor->is_searching = true;
	actor->can_share_sightings = slot_type_enabled(_behavior_share_sightings);
	state->callout_delay_ticks = NONE;
	actor->is_retreat_blocked = false;
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->last_seen_time >= 0)
		{
			real draw = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
			state->callout_delay_ticks = (short)real_to_long((k_minimum_search_callout_seconds + (draw + draw)) *
				g_game_time_globals->ticks_per_second);
			// Check the clump now and again on the scheduled tick. Discard the first result, as in the original.
			clump_can_announce_search(node->prop_index, actor_index, actor->clump_index);
		}
	}
	return true;
}

// Stops searching and sharing sightings.
// @retail 0x1b5dd0
void __stdcall actor_behavior_target_search_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->is_searching = false;
	actor->can_share_sightings = false;
}

// Decides whether the return to a firing position goes on. Returns the target search behavior if another search is
// due, even on arrival. Otherwise the return continues until arrival, then ends with NONE.
// @retail 0x1b5ee0
short __stdcall actor_behavior_after_search_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_continue;

	if (actor_behavior_target_search_priority(actor_index) > 0)
		result = _behavior_target_search;
	else if (actor_get(actor_index)->route_status == k_route_arrived)
		result = g_actor_behavior_result_none;
	return result;
}

// Lets the actor play idle animations on its way back to a firing position.
// @retail 0x1b5fe0
void __stdcall actor_behavior_after_search_control(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->allows_idle_animation = true;
}

s_reference g_ai_area_reference_none = {NONE, NONE};

// Returns the prop, the record of a target that a group of nearby actors shares. It holds their search history.
// The lookup is that of prop_get in props.h, which is a macro. This function stands to match the original's code.
inline s_ai_prop *prop_get_shared(long prop_index)
{
	return (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
}

// Moves the area that the group is searching now, if any, into the history. Always returns true.
// The history keeps the last five areas.
// @retail 0x1b6010
bool prop_search_record_area(long prop_index)
{
	s_ai_prop *prop = prop_get_shared(prop_index);

	if (!REFERENCE_EQUAL(prop->current_area, g_ai_area_reference_none))
	{
		prop->history.areas[prop->history_index] = prop->current_area;
		prop->current_area.entry_index = NONE;
		prop->current_area.block_or_type = NONE;
		prop->history_index = (prop->history_index + 1) % k_search_area_history_count;
		prop->history_count = prop->history_count + 1 > k_search_area_history_count ?
			k_search_area_history_count : prop->history_count + 1;
	}
	return true;
}

// Tells whether the group has searched this area recently. Returns true if the zone and area match one of the last
// five areas recorded for this prop.
// The current area enters the history when prop_search_record_area runs.
// The pointers match the original's code.
// @retail 0x1b6070
bool prop_search_has_visited_area(long prop_index, short zone_index, short area_index)
{
	bool result = false;
	short const *zone_reference = &zone_index;
	short const *area_reference = &area_index;
	s_ai_prop *prop = prop_get_shared(prop_index);
	s_reference reference;

	/* Search history puts the zone in entry_index and the area in block_or_type. A level firing position puts its
	   zone in block_or_type. */
	reference.entry_index = *zone_reference;
	reference.block_or_type = *area_reference;
	for (short i = 0; i < prop->history_count; i++)
	{
		if (REFERENCE_EQUAL(reference, prop->history.areas[i]))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Sets the current search area and returns true if the area is absent from the recent history.
// Otherwise returns false and leaves the current area alone.
// @retail 0x1b60d0
bool prop_search_set_new_area(long prop_index, short zone_index, short area_index)
{
	bool result = false;

	if (!prop_search_has_visited_area(prop_index, zone_index, area_index))
	{
		s_ai_prop *prop = prop_get_shared(prop_index);

		prop->current_area.entry_index = zone_index;
		prop->current_area.block_or_type = area_index;
		result = true;
	}
	return result;
}

s_slot_child g_actor_behavior_target_search_child_table[] =
{
	{_behavior_inspect, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_request_support, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_track_target, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_share_sightings, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_search_area, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_target_search_mask = k_target_search_states;

s_slot_group_handler g_actor_behavior_target_search =
{
	{
		_behavior_target_search, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_target_search_priority, actor_behavior_target_search_evaluate, actor_behavior_target_search_start,
			actor_behavior_target_search_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_target_search_choose, (long)NUMBEROF(g_actor_behavior_target_search_child_table), g_actor_behavior_target_search_child_table
};
static c_slot_mask_initializer actor_target_search_initialize_mask(g_actor_behavior_target_search.head.mask,
	g_actor_behavior_target_search_mask);

long g_actor_behavior_after_search_mask = k_after_search_states;

s_slot_action_handler g_actor_behavior_after_search =
{
	{
		_behavior_after_search, _slot_action, 0, k_initial_decision_stamp, 0,
		0, actor_behavior_after_search_evaluate, actor_behavior_start_reset_movement, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_after_search_move, 0, actor_behavior_after_search_control
};
static c_slot_mask_initializer actor_after_search_initialize_mask(g_actor_behavior_after_search.head.mask,
	g_actor_behavior_after_search_mask);

// Tries to move the actor to a firing position and always returns true, even if the move fails.
// The actor searches only when it has no valid path and can update its path.
// @retail 0x1b5f30
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot)
{
	if (!actor_get(actor_index)->has_valid_path && actor_get(actor_index)->can_update_path)
	{
		byte *scratch = ai_scratch_buffer_get();
		s_firing_position_request request;
		bool has_valid_search_path;

		after_search_request_initialize(&request);
		request.type = _firing_position_search_after_search;

		s_reference reference = actor_find_firing_position(actor_index, &request, 0, 0, scratch, &has_valid_search_path);
		if (!REFERENCE_EQUAL(reference, g_firing_position_none))
			actor_adopt_firing_position(actor_index, reference, NONE, scratch, has_valid_search_path, true);
		ai_scratch_buffer_release(scratch);
	}

	return true;
}

// Chooses the next step of the search. Returns its behavior type, the continue result to keep the current child or
// NONE to stop. The search cycles through its children. A new target or restart resets the cycle but leaves the timers
// running.
// If a child aborts the group or no child can run, the chooser ends the search silently.
// @retail 0x1b5e00
short __stdcall actor_behavior_target_search_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_target_search_slot *state = (s_target_search_slot *)&actor->slots[level];

	if (actor->current_target_prop_ref_index != NONE)
	{
		// The full tracking view names the individual search flags.
		s_prop_tracking_view *view = (s_prop_tracking_view *)prop_node_view(prop_node_get(actor->current_target_prop_ref_index));

		if (view && !view->is_search_complete)
		{
			if (state->prop_ref_index != actor->current_target_prop_ref_index)
			{
				state->prop_ref_index = actor->current_target_prop_ref_index;
				state->header.child_index = NONE;
			}
			if (view->needs_search_restart)
			{
				view->needs_search_restart = false;
				state->header.child_index = NONE;
			}
			// The console callback declares a bool, but the caller passes the full slot address.
			result = actor_behavior_choose_looping(actor_index, *(long *)&candidate_slot, level);
			if (result == g_actor_behavior_result_none)
				prop_search_finish(actor->current_target_prop_ref_index, _search_finish_silently, actor_index);
		}
	}
	return result;
}

enum
{
	_dialogue_support_tracking = 0x92
};

#define k_support_radius 4.0f

// Asks the nearest eligible searcher for covering fire and always returns no behavior.
// Only members of the actor's clump qualify that are less than four units away and search the same prop's last known
// position. If one already has the support behavior, the actor makes no request.
// @retail 0x1b57f0
short __stdcall actor_behavior_request_support_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && actor->clump_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->search_mode == _search_last_known_position)
		{
			real best_weight = 0.0f;
			long nearest_ally_index = NONE;
			s_clump_member_iterator iterator;
			s_actor_view *ally;

			// Only an ally that also searches for this target by its last known position can help.
			iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
			while ((ally = clump_next_member(&iterator)) != NULL)
			{
				long ally_index = iterator.index;

				if (ally != actor && ally->current_target_prop_ref_index != NONE)
				{
					s_prop_node_view *ally_node = prop_node_get(ally->current_target_prop_ref_index);

					if (ally_node->prop_index == node->prop_index &&
						(actor_behavior_find_level(ally_index, _behavior_target_search) != NONE ||
						 actor_behavior_find_level(ally_index, _behavior_joint_search) != NONE))
					{
						s_prop_view_fields *ally_view = prop_node_view(ally_node);

						if (ally_view && ally_view->search_mode == _search_last_known_position)
						{
							real distance = distance3d(&actor->position, &ally->position);

							if (distance < k_support_radius)
							{
								// Skip the request even if the ally supports someone else.
								if (actor_behavior_find_level(ally_index, _behavior_support_ally) != NONE)
									goto done;

								real weight = 1.0f / (distance + 1.0f);

								if (weight > best_weight)
								{
									best_weight = weight;
									nearest_ally_index = ally_index;
								}
							}
						}
					}
				}
			}

			// Ask the ally's target search group to consider giving support.
			// _behavior_track_target below identifies the behavior to support. It gives no order to the ally.
			// Support lasts only while this actor's stack contains it in any state and both share the target.
			// The queue can reject the request. If accepted, it lasts for one second's worth
			// of ticks. The timer advances only when an action accepts a behavior decision.
			if (nearest_ally_index != NONE)
			{
				s_actor_view *supporter = actor_get(nearest_ally_index);

				supporter->support_ally_index = actor_index;
				supporter->support_ally_behavior_type = _behavior_track_target;
				supporter->support_dialogue_type = _dialogue_support_tracking;
				// Request a place just after inspection in that group, even if the ally is searching
				// together with other actors in a joint search.
				actor_behavior_queue_request(nearest_ally_index, _behavior_support_ally,
					g_game_time_globals->ticks_per_second, k_actor_priority_high,
					_behavior_target_search, _behavior_inspect, _insertion_after);
			}
		}
	}
done:
	return g_actor_behavior_result_none;
}

s_slot_trigger_handler g_actor_behavior_request_support =
{
	_behavior_request_support, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
	actor_behavior_request_support_trigger
};
