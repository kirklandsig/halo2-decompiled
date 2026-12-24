// @flags /O2 /arch:SSE /Gr
/* The search for a target that the actor has lost sight of (behavior group 0x22) and the return to a firing
   position after it (type 0x27). The file also keeps the last five areas searched for each prop. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include <string.h>

short __stdcall actor_behavior_search_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_search_start(long actor_index, s_slot *slot);
short __stdcall actor_behavior_search_choose(long actor_index, short level, t_slot_choice_argument active);
short __stdcall actor_behavior_after_search_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot);

// Priority 3 while the actor tracks a target that is out of sight and whose search is not over.
// @retail 0x1b5a20
short __stdcall actor_behavior_search_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->state >= 3 && !view->is_search_finished)
			result = 3;
	}
	return result;
}

/* The search group times both the search and its callout from start_time. */
struct s_slot_22
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d;
	short duration_ticks;
	short callout_delay_ticks;
	byte unknown12[2];
	long start_time;
	long prop_index;
	byte unknown1c[0x40 - 0x1c];
};

/* The start of the character's tracking settings, as actor_get_character_tracking_settings returns them: the
   bounds of the length of a search, in seconds. */
struct s_character_search_duration
{
	dword flags;
	real minimum_time;
	real maximum_time;
};

void *actor_get_character_tracking_settings(long actor_index);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

void prop_search_finish(long prop_ref_index, short type, long actor_index);

// Ends the search once its duration has passed. Any finished search can lead to behavior 0x27.
// The actor requests a call only on the scheduled tick and with the group's approval.
// The final test reads view without a null check, as in the original.
// @retail 0x1b5aa0
short __stdcall actor_behavior_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		if (node->state >= 3)
		{
			s_prop_view_fields *view = prop_node_view(node);
			if (view && !view->is_search_finished)
			{
				s_slot_22 *state = (s_slot_22 *)slot;
				if (state->start_time + state->duration_ticks < g_game_time_globals->game_time)
				{
					prop_search_finish(actor->prop_index, 1, actor_index);
				}
				else
				{
					if (state->callout_delay_ticks != NONE && state->start_time + state->callout_delay_ticks == g_game_time_globals->game_time &&
						clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
						ai_dialogue_request_actor_line(0x2c, actor_index, NULL, node->object_index, NONE);
					result = g_actor_behavior_result_continue;
				}
			}
			if (view->is_search_finished && g_actor_behavior_handler_table[0x27]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
				(g_actor_behavior_handler_table[0x27]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
				(bool)((g_actor_behavior_allowed_types[0x27 >> 5] >> (0x27 & 31)) & 1))
				result = 0x27;
		}
	}
	return result;
}

// Draws the length of the search, 8 seconds without settings, and a delay of two to four seconds before a
// call if the target was ever seen. The result of the last call is not used, as in the original.
// @retail 0x1b5c00
bool __stdcall actor_behavior_search_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_22 *state = (s_slot_22 *)slot;
	real ticks = 8.0f;
	s_character_search_duration *character = (s_character_search_duration *)actor_get_character_tracking_settings(actor_index);

	if (character)
		ticks = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, character->minimum_time, character->maximum_time);
	state->duration_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * ticks);
	state->start_time = g_game_time_globals->game_time;
	state->unknown0c = false;
	state->prop_index = NONE;
	actor->is_searching = true;
	actor->can_share_sightings = slot_type_enabled(0x25);
	state->callout_delay_ticks = NONE;
	actor->is_retreat_blocked = false;
	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->last_seen_time >= 0)
		{
			real draw = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
			state->callout_delay_ticks = (short)real_to_long((2.0f + (draw + draw)) * g_game_time_globals->ticks_per_second);
			clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index);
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

// Goes back to the search (type 0x22) when the target calls for one again, and ends on arrival.
// @retail 0x1b5ee0
short __stdcall actor_behavior_after_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;

	if (actor_behavior_search_priority(actor_index) > 0)
		result = 0x22;
	else if (actor_get(actor_index)->route_status == 2)
		result = g_actor_behavior_result_none;
	return result;
}

// Lets the actor play idle animations.
// @retail 0x1b5fe0
void __stdcall actor_behavior_after_search_control(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->allows_idle_animation = true;
}

/* An element of g_props (0xc4 bytes) as the search history uses it: the last five areas searched for the
   prop, in a ring, and the area that is searched now. An area is a zone of firing positions and an index in
   it. */
struct s_vehicle_charge_prop
{
	byte unknown00[0x3e];
	s_reference history[5];
	char history_index;
	char history_count;
	s_reference current;
	byte unknown58[0xc4 - 0x58];
};

s_reference g_ai_area_reference_none = {NONE, NONE};

inline s_vehicle_charge_prop *prop_get_search_history(long index)
{
	return (s_vehicle_charge_prop *)(g_props->data + (index & 0xffff) * sizeof(s_vehicle_charge_prop));
}

// Moves the area that is searched now, if any, into the history of the last five. Always returns true.
// @retail 0x1b6010
bool prop_search_record_area(long index)
{
	s_vehicle_charge_prop *element = prop_get_search_history(index);

	if (*(long *)&element->current != *(long *)&g_ai_area_reference_none)
	{
		element->history[element->history_index] = element->current;
		element->current.entry_index = NONE;
		element->current.block_or_type = NONE;
		element->history_index = (element->history_index + 1) % 5;
		element->history_count = element->history_count + 1 > 5 ? 5 : element->history_count + 1;
	}
	return true;
}

// Tells whether an area is among the last five searched for the prop. unknown0 is the zone and unknown2 the
// area in it. They are read through pointers to match the original's code.
// @retail 0x1b6070
bool prop_search_has_visited_area(long index, short unknown0, short unknown2)
{
	bool result = false;
	short const *unknown0_reference = &unknown0;
	short const *unknown2_reference = &unknown2;
	s_vehicle_charge_prop *element = prop_get_search_history(index);
	s_reference reference;

	reference.entry_index = *unknown0_reference;
	reference.block_or_type = *unknown2_reference;
	for (short i = 0; i < element->history_count; i++)
	{
		if (*(long *)&reference == *(long *)&element->history[i])
		{
			result = true;
			break;
		}
	}
	return result;
}

// Makes an area the one that is searched now, unless it is in the history. The parameters are those of
// prop_search_has_visited_area.
// @retail 0x1b60d0
bool prop_search_set_new_area(long index, short unknown0, short unknown2)
{
	bool result = false;

	if (!prop_search_has_visited_area(index, unknown0, unknown2))
	{
		s_vehicle_charge_prop *element = prop_get_search_history(index);

		element->current.entry_index = unknown0;
		element->current.block_or_type = unknown2;
		result = true;
	}
	return result;
}

/* The children of the search group: inspecting the last known place, asking for support, tracking, sharing
   sightings and searching areas. */
s_slot_child g_actor_behavior_search_child_table[5] =
{
	{0x23, 0, NONE, {0}, 0.0f, 0, 0},
	{0x28, 0, NONE, {0}, 0.0f, 0, 0},
	{0x24, 0, NONE, {0}, 0.0f, 0, 0},
	{0x25, 0, NONE, {0}, 0.0f, 0, 0},
	{0x26, 0, NONE, {0}, 0.0f, 0, 0},
};

// Alert states 2 to 9, on foot or driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_search_mask = 0xffc;

s_slot_handler_1 g_actor_behavior_target_search =
{
	{
		0x22, 1, 0, -2, 0,
		actor_behavior_search_priority, actor_behavior_search_evaluate, actor_behavior_search_start, actor_behavior_search_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_search_choose, 5, g_actor_behavior_search_child_table
};
static c_slot_mask_initializer actor_target_search_initialize_mask(g_actor_behavior_target_search.head.mask, g_actor_behavior_search_mask);

// Alert states 0 to 6, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_after_search_mask = 0x47f;

s_slot_handler_2 g_actor_behavior_after_search =
{
	{
		0x27, 2, 0, -2, 0,
		0, actor_behavior_after_search_evaluate, actor_behavior_start_reset_movement, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_after_search_move, 0, actor_behavior_after_search_control
};
static c_slot_mask_initializer actor_after_search_initialize_mask(g_actor_behavior_after_search.head.mask, g_actor_behavior_after_search_mask);

// Finds a firing position and sends the actor there, unless it already has a path.
// @retail 0x1b5f30
bool __stdcall actor_behavior_after_search_move(long actor_index, s_slot *slot)
{
	if (!actor_get(actor_index)->has_valid_path && actor_get(actor_index)->can_update_path)
	{
		byte *scratch = ai_scratch_buffer_get();
		s_firing_position_request request;
		bool unknown;

		request_initialize(&request);
		request.type = 8;

		s_reference reference = actor_find_firing_position(actor_index, &request, 0, 0, scratch, &unknown);
		if (!REFERENCE_EQUAL(reference, g_firing_position_none))
			actor_adopt_firing_position(actor_index, reference, NONE, scratch, unknown, true);
		ai_scratch_buffer_release(scratch);
	}

	return true;
}

short actor_behavior_choose_looping(long actor_index, long argument, short level);
void prop_search_finish(long prop_ref_index, short type, long actor_index);

// Chooses the next way to search, going through the children in a loop. Starts over for a new target or when
// search_flags[2] of its view is set, and finishes the search when nothing is left to do.
// @retail 0x1b5e00
short __stdcall actor_behavior_search_choose(long actor_index, short level, t_slot_choice_argument active)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_22 *state = (s_slot_22 *)&actor->slots[level];

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));

		if (view && !view->is_search_finished)
		{
			if (state->prop_index != actor->prop_index)
			{
				state->prop_index = actor->prop_index;
				state->header.child_index = NONE;
			}
			if (view->search_flags[2])
			{
				view->search_flags[2] = 0;
				state->header.child_index = NONE;
			}
			/* The whole word of the argument is passed on, not only its flag. */
			result = actor_behavior_choose_looping(actor_index, *(long *)&active, level);
			if (result == g_actor_behavior_result_none)
				prop_search_finish(actor->prop_index, 0, actor_index);
		}
	}
	return result;
}
