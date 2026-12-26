// @flags /O2 /arch:SSE /Gr
// Search for a lost target, remember the areas checked and return to a firing position.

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
#include "aim_assist_and_behavior_choice.h"
#include "ai.h"

enum
{
	_search_finish_silently = 0,
	_search_timeout = 1,
	_dialogue_announce_search = 0x2c,
	_firing_position_after_search = 8,
	k_search_area_history_count = 5,
	k_after_search_states = 0x47f, // Alert states 0 through 6 on foot.
	k_search_restart_index = 2 // needs_search_restart in s_prop_tracking_view.
};

#define k_default_investigation_seconds 8.0f
#define k_minimum_search_callout_seconds 2.0f

short __stdcall actor_behavior_search_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot);

// Priority 3 while the search is unfinished and the actor remembers the target or is reacquiring it.
// @retail 0x1b5a20
short __stdcall actor_behavior_search_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->state >= _prop_remembered && !view->is_search_finished)
			result = k_actor_priority_high;
	}
	return result;
}

// Call out only on the scheduled tick. A timeout or a search finished by a child
// can send the actor back to a firing position.
// @retail 0x1b5aa0
short __stdcall actor_behavior_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		if (node->state >= _prop_remembered)
		{
			s_prop_view_fields *view = prop_node_view(node);
			if (view && !view->is_search_finished)
			{
				s_target_search_slot *state = (s_target_search_slot *)slot;
				if (state->start_time + state->duration_ticks < g_game_time_globals->game_time)
				{
					prop_search_finish(actor->prop_ref_index, _search_timeout, actor_index);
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
			if (view->is_search_finished &&
				g_actor_behavior_handler_table[_behavior_after_search]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
				(g_actor_behavior_handler_table[_behavior_after_search]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
				(bool)((g_actor_behavior_allowed_types[_behavior_after_search >> k_behavior_type_word_shift] >>
					(_behavior_after_search & k_behavior_type_bit_mask)) & 1))
				result = _behavior_after_search;
		}
	}
	return result;
}

// Schedule a callout two to four seconds into the search if the actor ever saw the target.
// @retail 0x1b5c00
bool __stdcall actor_behavior_search_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_target_search_slot *state = (s_target_search_slot *)slot;
	real duration_seconds = k_default_investigation_seconds;
	s_character_tracking_settings *character = (s_character_tracking_settings *)actor_get_character_tracking_settings(
		actor_index);

	if (character)
		duration_seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
			character->minimum_time, character->maximum_time);
	state->duration_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * duration_seconds);
	state->start_time = g_game_time_globals->game_time;
	state->unknown0c = false;
	state->prop_ref_index = NONE;
	actor->is_searching = true;
	actor->can_share_sightings = slot_type_enabled(_behavior_share_sightings);
	state->callout_delay_ticks = NONE;
	actor->is_retreat_blocked = false;
	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->last_seen_time >= 0)
		{
			real draw = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
			state->callout_delay_ticks = (short)real_to_long((k_minimum_search_callout_seconds + (draw + draw)) *
				g_game_time_globals->ticks_per_second);
			// Check the clump now as well as on the scheduled tick. The first result is discarded, as in the original.
			clump_can_announce_search(node->prop_index, actor_index, actor->clump_index);
		}
	}
	return true;
}

// @retail 0x1b5dd0
void __stdcall actor_behavior_search_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->is_searching = false;
	actor->can_share_sightings = false;
}

// Go back to target search if a target calls for one again before arrival.
// @retail 0x1b5ee0
short __stdcall actor_behavior_after_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;

	if (actor_behavior_search_priority(actor_index) > 0)
		result = _behavior_target_search;
	else if (actor_get(actor_index)->route_status == k_route_arrived)
		result = g_actor_behavior_result_none;
	return result;
}

// Lets the actor play idle animations.
// @retail 0x1b5fe0
void __stdcall actor_behavior_after_search_control(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->allows_idle_animation = true;
}

// Each prop remembers the current area and a ring of recently searched areas.
struct s_prop_search_history_view
{
	byte unknown00[0x3e];
	s_reference history[k_search_area_history_count];
	char history_index;
	char history_count;
	s_reference current;
	byte unknown58[sizeof(s_ai_prop) - 0x58];
};

CHECK_SIZE(s_prop_search_history_view, sizeof(s_ai_prop));

s_reference g_ai_area_reference_none = {NONE, NONE};

inline s_prop_search_history_view *prop_get_search_history(long prop_index)
{
	return (s_prop_search_history_view *)(g_props->data + (prop_index & 0xffff) * sizeof(s_prop_search_history_view));
}

// Moves the area that is searched now, if any, into the history of the last five. Always returns true.
// @retail 0x1b6010
bool prop_search_record_area(long prop_index)
{
	s_prop_search_history_view *search = prop_get_search_history(prop_index);

	if (!REFERENCE_EQUAL(search->current, g_ai_area_reference_none))
	{
		search->history[search->history_index] = search->current;
		search->current.entry_index = NONE;
		search->current.block_or_type = NONE;
		search->history_index = (search->history_index + 1) % k_search_area_history_count;
		search->history_count = search->history_count + 1 > k_search_area_history_count ?
			k_search_area_history_count : search->history_count + 1;
	}
	return true;
}

// Check only completed areas. The current area enters the history when prop_search_record_area runs.
// The pointers match the original's code.
// @retail 0x1b6070
bool prop_search_has_visited_area(long prop_index, short zone_index, short area_index)
{
	bool result = false;
	short const *zone_reference = &zone_index;
	short const *area_reference = &area_index;
	s_prop_search_history_view *search = prop_get_search_history(prop_index);
	s_reference reference;

	/* Search history stores the zone in entry_index and the area in block_or_type.
	   A firing position reference stores its zone in block_or_type. */
	reference.entry_index = *zone_reference;
	reference.block_or_type = *area_reference;
	for (short i = 0; i < search->history_count; i++)
	{
		if (REFERENCE_EQUAL(reference, search->history[i]))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Skip areas still in the recent search history.
// @retail 0x1b60d0
bool prop_search_set_new_area(long prop_index, short zone_index, short area_index)
{
	bool result = false;

	if (!prop_search_has_visited_area(prop_index, zone_index, area_index))
	{
		s_prop_search_history_view *search = prop_get_search_history(prop_index);

		search->current.entry_index = zone_index;
		search->current.block_or_type = area_index;
		result = true;
	}
	return result;
}

s_slot_child g_actor_behavior_search_child_table[] =
{
	{_behavior_inspect, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_request_support, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_track_target, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_share_sightings, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_search_area, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_search_mask = k_target_search_states;

s_slot_handler_1 g_actor_behavior_target_search =
{
	{
		_behavior_target_search, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_search_priority, actor_behavior_search_evaluate, actor_behavior_search_start,
			actor_behavior_search_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_search_choose, (long)NUMBEROF(g_actor_behavior_search_child_table), g_actor_behavior_search_child_table
};
static c_slot_mask_initializer actor_target_search_initialize_mask(g_actor_behavior_target_search.head.mask,
	g_actor_behavior_search_mask);

long g_actor_behavior_after_search_mask = k_after_search_states;

s_slot_handler_2 g_actor_behavior_after_search =
{
	{
		_behavior_after_search, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		0, actor_behavior_after_search_evaluate, actor_behavior_start_reset_movement, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_after_search_move, 0, actor_behavior_after_search_control
};
static c_slot_mask_initializer actor_after_search_initialize_mask(g_actor_behavior_after_search.head.mask,
	g_actor_behavior_after_search_mask);

// Finds a firing position and sends the actor there, unless it already has a path.
// @retail 0x1b5f30
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot)
{
	if (!actor_get(actor_index)->has_valid_path && actor_get(actor_index)->can_update_path)
	{
		byte *scratch = ai_scratch_buffer_get();
		s_firing_position_request request;
		bool has_valid_search_path;

		request_initialize(&request);
		request.type = _firing_position_after_search;

		s_reference reference = actor_find_firing_position(actor_index, &request, 0, 0, scratch, &has_valid_search_path);
		if (!REFERENCE_EQUAL(reference, g_firing_position_none))
			actor_adopt_firing_position(actor_index, reference, NONE, scratch, has_valid_search_path, true);
		ai_scratch_buffer_release(scratch);
	}

	return true;
}

// Start from the first child when the target changes or its search progress resets.
// @retail 0x1b5e00
short __stdcall actor_behavior_search_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_target_search_slot *state = (s_target_search_slot *)&actor->slots[level];

	if (actor->prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_ref_index));

		if (view && !view->is_search_finished)
		{
			if (state->prop_ref_index != actor->prop_ref_index)
			{
				state->prop_ref_index = actor->prop_ref_index;
				state->header.child_index = NONE;
			}
			if (view->search_flags[k_search_restart_index])
			{
				view->search_flags[k_search_restart_index] = 0;
				state->header.child_index = NONE;
			}
			// Read the full address of the candidate slot even though the console callback declares a bool.
			result = actor_behavior_choose_looping(actor_index, *(long *)&candidate_slot, level);
			if (result == g_actor_behavior_result_none)
				prop_search_finish(actor->prop_ref_index, _search_finish_silently, actor_index);
		}
	}
	return result;
}
