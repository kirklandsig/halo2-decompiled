// @flags /O2 /Ob1 /arch:SSE /Gr
// Lets scripts spawn, kill, move, order and query squads and actors, change teams and put actors into vehicles.
// An actor controls a unit (a biped or vehicle) or a swarm of creatures.
// An AI index selects a squad, a squad group, an actor or a starting location. Start with ai_actor_iterator_new
// and ai_squad_iterator_new to see which actors or squads each selection yields.
// Scripts can also queue command scripts, which direct the current actor's movement, targeting and animation.
// A script definition can run on several actors. Each queue entry is a separate instance with its own orders.
// A joint command script gives several actors one script thread, with or without a scene. The leader's copy runs it.
// A scene also gives each of those actors a named role.
// Other commands control perception, health, dialogue and where an actor looks, or create a named flock.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "tag_links.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "game_time_conversion.h"
#include "object_datum.h"
#include "globals.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "command_scripts.h"
#include "units.h"
#include "slot_handler.h"
#include "script_object_list.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include "real_math_types.h"
#include "data_array.h"
#include "object_markers.h"
#include "unit_script_functions.h"
#include <stdlib.h>
#include <string.h>
#include "path_node_bindings.h"
#include "record_pool.h"
#include "object_list_creation.h"
#include "actor_unit_management.h"
#include "object_vitality_floor.h"
#include "object_queries.h"
#include "object_regions.h"
#include "actor_location_and_unit_state.h"
#include "squad_management.h"
#include "squad_initialization.h"
#include "swarm.h"
#include "ai.h"
#include "ai_triggers_and_scenes.h"
#include "game_allegiances.h"
#include "simulation_entity_create.h"
#include "actor_behavior_vehicle_enter.h"
#include "unit_seat_filters.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior.h"
#include "unit_requests.h"
#include "x87_round.h"
#include "character_tag_accessors.h"
#include "actors.h"
#include "hs_game_evaluators.h"
#include "sound_impulse_playback.h"
#include "ai_dialogue_playback.h"
#include "scenario_flocks.h"
#include "creature_object_type.h"
#include "vector_angle_and_perpendicular.h"
#include "vector_magnitudes.h"
#include "view_projection_and_weather.h"
#include "object_transforms.h"
#include "object_attachment.h"
#include "actor_movement_goals.h"
#include "actor_lifecycle.h"
#include "object_deletion.h"
#include "object_memory_and_update.h"
#include "actor_datum.h"
#include "ai_clumps.h"
#include "ai_team_sides.h"
#include "bit_vector.h"
#include "game_loop.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "props.h"
#include "unit_object_type.h"
#include "unit_record.h"

// The top two bits select the kind. A starting location sets both bits
// and stores its squad in the rest of the high word.
#define k_ai_type_high_bits 0xc0000000

enum
{
	k_ai_location_squad_mask = 0x3fff,
	k_ai_type_low_bits = 3,
	k_death_protection_flag = 0x4000,
	k_alliance_incident_limit = 5
};

enum
{
	k_script_gaze_priority = 1,
	k_vehicle_entry_level = 1,
	k_squad_seat_capacity = 320,
	k_clump_mask_words = 1,
	k_vehicle_load_candidate_limit = 64
};

#define k_easy_incident_decay_seconds 10.0f
#define k_normal_incident_decay_seconds 15.0f
#define k_heroic_incident_decay_seconds 40.0f
#define k_legendary_incident_decay_seconds 90.0f

#define k_script_reveal_seconds 5.0f
#define k_script_gaze_seconds 2.0f
#define k_player_gaze_base_score 0.1f
#define k_player_gaze_perceived_score 15.1f
#define k_player_gaze_bonus_range 15.0f

// Seat scores. ai_load_vehicle ranks the compatible seats of one vehicle for each actor in turn.
// ai_board_squad_vehicles ranks the available seats among the first 320 collected. Even the best can go unclaimed.
// A boarding seat lets an attacker strike the vehicle's riders. Unless it also steers or controls a weapon,
// ai_load_vehicle ranks it last and ai_board_squad_vehicles skips it.
#define k_load_driver_score 3.0f
#define k_load_gunner_score 2.0f
#define k_load_passenger_score 1.0f
#define k_load_boarding_score 0.1f
#define k_squad_armed_driver_score 3.0f
#define k_squad_driver_score 5.0f
#define k_squad_gunner_score 20.0f
#define k_squad_passenger_score 1.0f

// Returns the common fields of a live object, including the vitality flags used by scripts.
// The header points to the object's bytes. Unit and vehicle records extend these common fields.
inline s_object_common_datum *ai_script_object_get(long object_index)
{
	return (s_object_common_datum *)object_header_get(object_index)->object;
}

// Returns the selected actor's handle (slot and generation number), or NONE if no actor resolves.
// Direct actor references work even while AI is inactive.
// Supply an occupied slot because the lookup reads its generation number without checking occupancy.
// With active AI, a starting location selects the first squad member with the same location name.
// @retail 0x272b70
long ai_index_resolve_actor(long ai_index)
{
	long actor_index = NONE;
	if (ai_index_get_type(ai_index) == _ai_index_type_actor)
	{
		actor_index = data_datum_index(g_actors, ai_index & k_ai_index_value_mask);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_starting_location)
	{
		short squad_index = (short)((ai_index >> k_high_word_shift) & k_ai_location_squad_mask);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < g_scenario->squad_count)
		{
			s_squad_placement_definition *squad = &g_scenario->squads[(word)squad_index];
			if (starting_location_index >= 0 && starting_location_index < squad->count)
			{
				s_squad_starting_location *starting_location = &squad->entries[starting_location_index];
				s_squad_actor_iterator iterator;
				squad_begin_member_walk(&iterator, squad_index);
				s_actor_datum *actor;
				while ((actor = squad_advance_member_cursor(&iterator)) != NULL)
				{
					if (actor->starting_location_name == starting_location->location_name)
					{
						actor_index = iterator.actor_index;
						break;
					}
				}
			}
		}
	}
	return actor_index;
}

/* Returns the first squad vehicle whose starting location name matches the selected location,
   or NONE if there is no match. */
// @retail 0x272c90
long ai_find_starting_location_vehicle(long ai_index)
{
	long vehicle_index = NONE;
	if ((ai_index & k_ai_type_high_bits) == k_ai_type_high_bits)
	{
		short squad_index = (short)((ai_index >> k_high_word_shift) & k_ai_location_squad_mask);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < g_scenario->squad_count)
		{
			s_squad_placement_definition *squad = &g_scenario->squads[(word)squad_index];
			if (starting_location_index >= 0 && starting_location_index < squad->count)
			{
				s_squad_starting_location *starting_location = &squad->entries[starting_location_index];
				long object_index = squad_get((word)squad_index)->first_vehicle_index;
				while (object_index != NONE)
				{
					s_vehicle_record *vehicle = (s_vehicle_record *)ai_script_object_get(object_index);
					if (vehicle->starting_location_name == starting_location->location_name)
					{
						vehicle_index = object_index;
						break;
					}
					object_index = vehicle->next_squad_vehicle_index;
				}
			}
		}
	}
	return vehicle_index;
}

// Starts a walk over one squad or over all squads of a group and its subgroups. ai_squad_iterator_next yields them.
// Other selections yield no squads.
// @retail 0x272d50
void ai_squad_iterator_new(long ai_index, s_ai_squad_iterator *iterator)
{
	if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
	{
		iterator->squad_group_index = ai_index & k_ai_index_value_mask;
		squad_group_begin_subtree_walk(&iterator->group_iterator, ai_index & k_ai_index_value_mask);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = ai_index & k_ai_index_value_mask;
	}
	else
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = NONE;
	}
}

// Starts a walk over the actors in a squad or group. ai_actor_iterator_next yields them.
// An actor or starting location is resolved to one actor up front.
// While AI is inactive, only a direct actor reference yields an actor.
// @retail 0x272d90
void ai_actor_iterator_new(long ai_index, s_ai_actor_iterator *iterator)
{
	short type = (short)(ai_index_get_type(ai_index) & k_ai_type_low_bits);
	iterator->single_actor = false;
	if (type == _ai_index_type_squad_group)
	{
		iterator->squad_group_index = ai_index & k_ai_index_value_mask;
		squad_group_begin_subtree_walk(&iterator->group_iterator, ai_index & k_ai_index_value_mask);
		squad_group_advance_subtree_cursor(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		squad_begin_member_walk(&iterator->squad_member_iterator, iterator->squad_index);
		iterator->actor_index = NONE;
	}
	else if (type == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->squad_index = ai_index & k_ai_index_value_mask;
		iterator->actor_index = NONE;
		squad_begin_member_walk(&iterator->squad_member_iterator, ai_index & k_ai_index_value_mask);
	}
	else if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		iterator->squad_index = NONE;
		iterator->squad_group_index = NONE;
		iterator->actor_index = ai_index_resolve_actor(ai_index);
		iterator->single_actor = true;
	}
	else
	{
		iterator->squad_index = NONE;
		iterator->squad_group_index = NONE;
		iterator->actor_index = NONE;
	}
}

/* Returns the next actor or NULL at the end. A squad walk sets actor_index on each step
   and clears it at the end. A single-actor walk uses the index set at the start and keeps it. */
// @retail 0x272e20
s_actor_datum *ai_actor_iterator_next(s_ai_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	while (iterator->squad_index != NONE)
	{
		actor = squad_advance_member_cursor(&iterator->squad_member_iterator);
		iterator->actor_index = iterator->squad_member_iterator.actor_index;
		if (actor)
			return actor;
		iterator->actor_index = NONE;
		if (iterator->squad_group_index == NONE)
			return actor;
		s_squad_datum *squad = squad_group_advance_subtree_cursor(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		if (!squad)
			return NULL;
		squad_begin_member_walk(&iterator->squad_member_iterator, iterator->squad_index);
		actor = NULL;
	}
	if (iterator->single_actor)
	{
		if (iterator->actor_index != NONE)
			actor = actor_datum_get(iterator->actor_index);
		iterator->single_actor = false;
		return actor;
	}
	return NULL;
}

/* Prepends a swarm creature to the script list. One actor controls all the creatures in a swarm.
   The count rises even if allocation fails. */
inline void ai_script_object_list_add(long list_index, long object_index)
{
	// Both pools store records as bytes. The low word of each index selects the slot.
	s_script_object_list *list = &((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
	long reference_index = record_pool_allocate(g_object_list_references);
	if (reference_index != NONE)
	{
		s_script_object_reference *reference = (s_script_object_reference *)(g_object_list_references->data +
			(reference_index & k_record_pool_index_mask) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}
	list->count++;
}

// Returns a new list of the selected actors' units and swarm creatures, or NONE if
// ai_index is NONE or no list is free. The script's empty reference gets an empty list.
// The count includes failed reference allocations.
// @retail 0x272ea0
long __stdcall ai_build_object_list(long ai_index)
{
	/* Read through a pointer to match the original's code. */
	long const *const selection_pointer = &ai_index;
	long list_index = NONE;
	if (*selection_pointer != NONE)
	{
		list_index = object_list_create();
		if (list_index != NONE)
		{
			s_ai_actor_iterator iterator;
			ai_actor_iterator_new(*selection_pointer, &iterator);
			s_actor_datum *actor;
			while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
			{
				if (actor->unit_index != NONE)
					object_list_prepend(list_index, actor->unit_index);
				if (actor->swarm_index != NONE)
				{
					s_swarm_creature_iterator object_iterator;
					object_iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
					object_iterator.index = NONE;
					while (swarm_creature_iterator_next(&object_iterator))
						ai_script_object_list_add(list_index, object_iterator.index);
				}
			}
		}
	}
	return list_index;
}

// Returns the controlling actor's script reference for a unit. Returns k_ai_index_none for NONE,
// a nonunit or a unit without an actor. The lookup assumes every object index other than NONE is live.
// @retail 0x272ff0
long ai_get_unit_actor_reference(long object_index)
{
	if (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)ai_script_object_get(object_index);
		if ((1 << unit->object_type) & k_object_unit_mask)
		{
			long actor_index = unit->actor_index;
			if (actor_index != NONE)
				return (actor_index & k_record_pool_index_mask) | k_ai_index_actor_flag;
		}
	}
	return k_ai_index_none;
}

// Return the object record for a live object, or NULL for NONE.
// Any index other than NONE must name a live object.
inline s_slot_object_view *object_get_or_null(long object_index)
{
	return object_index == NONE ? NULL : object_get(object_index);
}

/* Releases the actors controlling the listed units. Every entry must be a live unit. */
// @retail 0x273150
void ai_detach_list_actors(long list_index)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get_or_null(object_index);

		if (object->actor_index != NONE)
			actor_release_and_unlink(object->actor_index, false);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Sets or clears the object's death protection flag, skipping NONE.
// Clearing the flag leaves any protection from the damage definition in effect.
inline void ai_script_object_set_death_protection(long object_index, bool prevent_death)
{
	if (object_index != NONE)
	{
		word *flags = &ai_script_object_get(object_index)->vitality_flags_word;
		if (prevent_death)
			*flags |= (long)k_death_protection_flag;
		else
			*flags &= ~(long)k_death_protection_flag;
	}
}

// Turns the script's death protection flag on or off for each selected actor's unit or every creature in its swarm.
// @retail 0x273200
void ai_set_death_prevention(long ai_index, bool prevent_death)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		if (actor->unit_index != NONE)
		{
			ai_script_object_set_death_protection(actor->unit_index, prevent_death);
		}
		else if (actor->swarm_index != NONE)
		{
			s_swarm_creature_iterator object_iterator;

			object_iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			object_iterator.index = NONE;
			while (swarm_creature_iterator_next(&object_iterator))
				ai_script_object_set_death_protection(object_iterator.index, prevent_death);
		}
	}
}

/* Returns true if every unit or swarm creature checked has death protection and body vitality at or
   below 0.0002. Protection can come from the object or its damage definition. An empty selection passes. */
// @retail 0x2732e0
bool ai_is_at_vitality_floor(long ai_index)
{
	bool result = true;
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->unit_index != NONE)
		{
			result = object_is_at_vitality_floor(actor->unit_index);
		}
		else if (actor->swarm_index != NONE)
		{
			s_swarm_creature_iterator object_iterator;

			object_iterator.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			object_iterator.index = NONE;
			while (swarm_creature_iterator_next(&object_iterator))
			{
				result = object_is_at_vitality_floor(object_iterator.index);
				if (!result)
					break;
			}
		}
		if (!result)
			break;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

// Scripts change bits 7 and 8 of s_unit_record::state_flags. The bitfield view
// keeps the individual writes to the same word as in the original.
struct s_ai_script_unit_flags
{
	dword : 7;
	dword is_ignored : 1;
	dword has_target_priority_bonus : 1;
	dword : 23;
};
CHECK_SIZE(s_ai_script_unit_flags, sizeof(dword));

// Makes the AI ignore the units in a script object list or lets it notice them again.
// @retail 0x275160
void ai_set_units_ignored(long list_index, bool ignore)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
		{
			if (ignore)
				((s_ai_script_unit_flags *)&unit->state_flags)->is_ignored = true;
			else
				((s_ai_script_unit_flags *)&unit->state_flags)->is_ignored = false;
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Gives the units in a script object list higher priority as targets or removes the bonus.
// @retail 0x275270
void ai_set_target_priority_bonus(long list_index, bool give_bonus)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
		{
			if (give_bonus)
				((s_ai_script_unit_flags *)&unit->state_flags)->has_target_priority_bonus = true;
			else
				((s_ai_script_unit_flags *)&unit->state_flags)->has_target_priority_bonus = false;
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Allow or prevent cleanup of selected actors. Enabling cleanup marks their clumps for review.
// A clump is a group of actors that share target records. Cleanup can remove marked actors
// if the clump has never had player contact or last had it over ten seconds ago.
// An awake actor stays if less than 15 world units from a player or if its unit is potentially
// visible to one. Actors without units get only the distance check. Sleeping actors get neither check.
// @retail 0x2738a0
void ai_set_cleanup_eligibility(long ai_index, bool allow_cleanup)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		s_actor_datum *actor = ai_actor_iterator_next(&iterator);
		while (actor)
		{
			actor->is_cleanup_eligible = allow_cleanup;
			if (allow_cleanup && actor->clump_index != NONE)
				((s_clump *)g_clumps->data)[actor->clump_index & k_record_pool_index_mask].has_marked_actors = true;
			actor = ai_actor_iterator_next(&iterator);
		}
	}
}

// Makes the selected squads deaf or lets them hear again while AI is active.
// Actor and starting location selections have no effect.
// @retail 0x273900
void ai_suppress_squad_hearing(long ai_index, bool is_deaf)
{
	if (ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new_inline(&iterator, ai_index);
		while (ai_squad_iterator_next(&iterator))
		{
			if (g_ai_shared_state->active)
			{
				s_squad_datum *squad = squad_get(iterator.squad_index);
				if (is_deaf)
					squad->is_deaf = true;
				else
					squad->is_deaf = false;
			}
		}
	}
}

// Sets or clears the squad's blindness flag. Each actor keeps its own flag.
PRIVATE __forceinline void squad_mark_blind(s_squad_datum *squad, bool is_blind)
{
	if (is_blind)
		squad->is_blind = true;
	else
		squad->is_blind = false;
}

// Sets or clears blindness independently for squads or a single actor. Either flag blocks the actor's
// own sight. A mounted weapon in a vehicle still takes its visual detection from the driver.
// While AI is inactive, only a direct actor reference can change a flag.
// @retail 0x2739d0
void ai_set_blindness(long ai_index, bool is_blind)
{
	if (ai_index != NONE)
	{
		switch (ai_index_get_type(ai_index))
		{
		case _ai_index_type_squad:
		case _ai_index_type_squad_group:
		{
			s_ai_squad_iterator iterator;
			ai_squad_iterator_new(ai_index, &iterator);
			while (ai_squad_iterator_next(&iterator))
			{
				if (g_ai_shared_state->active)
					squad_mark_blind(squad_get(iterator.squad_index), is_blind);
			}
			break;
		}
		case _ai_index_type_actor:
		case _ai_index_type_starting_location:
		{
			long actor_index = ai_index_resolve_actor(ai_index);
			if (actor_index != NONE)
				actor_datum_get(actor_index)->is_blind = is_blind;
			break;
		}
		}
	}
}

// Converts seconds to ticks at the current tick rate using the current rounding mode.
inline long ai_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

/* Returns the next actor in the list and advances the iterator. Returns NULL at the end
   or while AI is inactive. The original inlines squad_advance_member_cursor here. */
static inline s_actor_datum *squad_actor_iterator_next_inlined(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

// Gives squad members with a reference to the object a five-second detection cue.
// This requires active AI and a single squad index.
// A prop is the clump's shared record of the object. Its references identify individual observers.
// Ignored props and suppressed perception bypass the cue. Mounted weapons in vehicles
// rely on the driver to detect the object.
// @retail 0x273d30
void ai_reveal_object_to_squad(long ai_index, long object_index)
{
	if (!(ai_index & k_ai_type_high_bits))
	{
		dword clump_bits[k_clump_mask_words];
		s_squad_actor_iterator iterator;
		s_actor_datum *actor;

		// Each clump needs only one search, even when several members belong to this squad.
		clump_bits[0] = 0;
		long squad_index = ai_index & k_ai_index_value_mask;
		squad_begin_member_walk(&iterator, squad_index);
		while ((actor = squad_actor_iterator_next_inlined(&iterator)) != NULL)
		{
			long clump_index = actor->clump_index;
			if (clump_index == NONE)
				continue;
			if (bit_vector_test(clump_bits, clump_index & k_record_pool_index_mask))
				continue;
			bit_vector_set(clump_bits, clump_index & k_record_pool_index_mask, true);

			long prop_index = ((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].first_prop;
			while (prop_index != NONE)
			{
				s_ai_prop *prop = &((s_ai_prop *)g_props->data)[prop_index & k_record_pool_index_mask];
				// A clump can include observers from other squads.
				if (prop->object_index == object_index)
				{
					long reference_index = prop->first_ref_index;
					while (reference_index != NONE)
					{
						s_prop_ref *reference = &((s_prop_ref *)g_prop_references->data)[
							reference_index & k_record_pool_index_mask];
						if (actor_datum_get(reference->actor_index)->squad_index == squad_index)
						{
							reference->recent_event_type = _prop_event_scripted;
							reference->event_remaining_ticks = (short)ai_seconds_to_ticks_round(k_script_reveal_seconds);
						}
						reference_index = reference->next_for_prop;
					}
				}
				prop_index = prop->next_index;
			}
		}
	}
}

// Enables or disables the behavior that approaches a target and adjusts spacing at close range.
// @retail 0x273ef0
void ai_set_close_approach(long ai_index, bool allow_approach)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		actor->is_close_approach_enabled = allow_approach;
		actor = ai_actor_iterator_next(&iterator);
	}
}

// The actor being updated, or NONE. Scripts can run during this actor's update and kill or erase it.
// Both commands test this index and do not remove the actor at once.
long g_ai_current_actor_index = NONE;

// Requests death for the selected actors' units and swarms, silently if requested.
// Releases each actor immediately except the one currently being updated.
// @retail 0x273670
void ai_kill_selected_actors(long ai_index, bool silent)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			actor_request_death(iterator.actor_index, silent, iterator.actor_index == g_ai_current_actor_index);
	}
}

// Requests spawning for the selected squads or a single starting location. Even if nothing spawns,
// a valid request records the selection, using the squad for a single starting location.
// @retail 0x273480
void ai_spawn_selection(long ai_index)
{
	if (ai_index != NONE)
	{
		long type = ai_index_get_type(ai_index);
		if (type == _ai_index_type_squad || type == _ai_index_type_squad_group)
		{
			s_ai_squad_iterator iterator;
			ai_squad_iterator_new_inline(&iterator, ai_index);
			while (ai_squad_iterator_next(&iterator))
				squad_spawn(NONE, iterator.squad_index, NONE, false, true);
			g_ai_shared_state->last_spawn_selection = ai_index;
		}
		else if (type == _ai_index_type_starting_location)
		{
			short squad_index = (short)((ai_index >> k_high_word_shift) & k_ai_location_squad_mask);
			short starting_location_index = (short)ai_index;
			if (squad_index >= 0 && squad_index < g_scenario->squad_count &&
				starting_location_index >= 0 &&
				starting_location_index < g_scenario->squads[(word)squad_index].count)
			{
				squad_spawn(1, squad_index, ai_index, false, true);
				g_ai_shared_state->last_spawn_selection = (word)squad_index;
			}
		}
	}
}

// Using the full actor record here changes the stack frame of ai_transfer_to_squad.
struct s_actor_squad_transfer_view
{
	byte unknown000[0x20];
	long next_actor_index;
	byte unknown024[0x34 - 0x24];
	long intended_squad_index;
};
CHECK_OFFSET(s_actor_squad_transfer_view, intended_squad_index, offsetof(s_actor_datum, intended_squad_index));

// Checks whether an AI index names the given squad or a group that contains it. Never true for an actor or a
// starting location.
// @retail 0x272c40
bool ai_index_has_squad(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad:
		result = squad_index == (ai_index & k_ai_index_value_mask);
		break;
	case _ai_index_type_squad_group:
		result = squad_is_in_group(squad_index, ai_index & k_ai_index_value_mask);
		break;
	case _ai_index_type_actor:
		result = false;
		break;
	case _ai_index_type_starting_location:
		result = false;
		break;
	}
	return result;
}

// Transfer the selected actors and squad vehicles to the destination squad.
// Actors unable to activate wait on the unassigned list with the new destination.
// NONE removes squad membership.
// @retail 0x274140
void ai_transfer_to_squad(long ai_index, long squad_index)
{
	short actor_count = 0;
	s_ai_squad_iterator squad_cursor;
	s_ai_actor_iterator actor_cursor;
	ai_actor_iterator_new(ai_index, &actor_cursor);
	while (ai_actor_iterator_next(&actor_cursor))
	{
		actor_reassign_squad_membership(actor_cursor.actor_index, squad_index);
		actor_count++;
	}

	// Redirect actors waiting to join a selected squad.
	long actor_index = g_ai_shared_state->first_unassigned_actor_index;
	while (actor_index != NONE)
	{
		s_actor_squad_transfer_view *actor = (s_actor_squad_transfer_view *)actor_datum_get(actor_index);
		if (actor->intended_squad_index != NONE)
		{
			bool was_selected = false;
			switch (ai_index_get_type(ai_index))
			{
			case _ai_index_type_squad:
				was_selected = actor->intended_squad_index == (ai_index & k_ai_index_value_mask);
				break;
			case _ai_index_type_squad_group:
				was_selected = squad_is_in_group(actor->intended_squad_index, ai_index & k_ai_index_value_mask);
				break;
			case _ai_index_type_actor:
			case _ai_index_type_starting_location:
				was_selected = false;
				break;
			}
			if (was_selected)
				actor->intended_squad_index = squad_index;
		}
		actor_index = actor->next_actor_index;
	}

	// Save each link before moving the vehicle to the destination list.
	s_squad_datum *squad;
	ai_squad_iterator_new_inline(&squad_cursor, ai_index);
	while ((squad = ai_squad_iterator_next(&squad_cursor)) != NULL)
	{
		long vehicle_index = squad->first_vehicle_index;
		while (vehicle_index != NONE)
		{
			long next_vehicle_index = ((s_vehicle_record *)OBJECT_DATUM_AT(vehicle_index))->next_squad_vehicle_index;
			squad_assign_vehicle(squad_index, vehicle_index);
			vehicle_index = next_vehicle_index;
		}
	}

	if (actor_count > 0 && squad_index != NONE)
		squad_initialize_orders_and_activity(squad_index);
	squad_update_pending_statistics();
}

/* Request spawning and try to load the selected squads' actors and vehicles into the transports
   of the squad named by squad_ai_index. The function ignores other reference types.
   A squad reference must name an existing squad.
   Boarding proceeds even if spawning fails or is deferred.
   Vehicles go first. Riders in vehicles outside their squad get an immediate exit request
   even if no seat is free. */
// @retail 0x2735c0
void ai_spawn_aboard_transports(long ai_index, long squad_ai_index)
{
	if (ai_index != NONE && squad_ai_index != NONE && !(squad_ai_index & k_ai_type_high_bits))
	{
		long target_squad_index = squad_ai_index & k_ai_index_value_mask;
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		while (ai_squad_iterator_next(&iterator))
		{
			squad_spawn(NONE, iterator.squad_index, NONE, false, true);
			squad_board_transport_vehicles(target_squad_index, iterator.squad_index);
		}
		g_ai_shared_state->last_spawn_selection = ai_index;
	}
}

// Enables active camouflage on the selected actors' units or starts fading it out.
// @retail 0x273eb0
void ai_set_active_camouflage(long ai_index, bool enable)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		actor_toggle_unit_cloaking(iterator.actor_index, enable);
}

// Returns the stored combatant count for a squad or group, counting swarm creatures individually.
// An actor or starting location returns 1 if the resolved actor is in combat and 0 otherwise.
// @retail 0x274090
short ai_get_combatant_count(long ai_index)
{
	short combatant_count = 0;

	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_actor:
	case _ai_index_type_starting_location:
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE && actor_is_engaged_in_combat(actor_index))
			combatant_count = 1;
		break;
	}
	case _ai_index_type_squad:
	{
		long squad_index = ai_index & k_ai_index_value_mask;
		if (squad_index >= 0 && squad_index < g_scenario->squad_count)
			combatant_count = squad_get(squad_index)->combatant_count;
		break;
	}
	case _ai_index_type_squad_group:
	{
		long squad_group_index = ai_index & k_ai_index_value_mask;
		if (squad_group_index >= 0 && squad_group_index < g_scenario->group_count)
			combatant_count = squad_group_get(squad_group_index)->combatant_count;
		break;
	}
	}
	return combatant_count;
}

// Neutralizes the unit's controls or makes the swarm's creatures stand idle, and marks the actor for reactivation.
inline void actor_reset_movement_controls(long actor_index)
{
	// This view matches the one in actor_set_braindead to preserve the code in both callers.
	s_actor_view *actor = (s_actor_view *)actor_datum_get(actor_index);
	if (actor->is_swarm && actor->swarm_index != NONE)
		swarm_request_idle(actor->swarm_index);
	else
		actor_neutralize_unit_controls(actor->unit_index);
	actor->needs_reactivation = true;
}

// Stops or restarts an actor's thinking. Stopping also resets its movement controls.
// Restarting raises an inactive actor to intermediate activity. Other activity levels stay unchanged.
inline void actor_set_braindead(long actor_index, bool stop_thinking)
{
	// The behavior view names activity_mode, which s_actor_datum omits.
	s_actor_view *actor = (s_actor_view *)actor_datum_get(actor_index);
	if (stop_thinking)
	{
		actor->activity_mode = _activity_inactive;
		actor_reset_movement_controls(actor_index);
	}
	else if (actor->activity_mode == _activity_inactive)
	{
		actor->activity_mode = _activity_intermediate;
	}
}

// Stop or restart thinking for all selected actors.
// @retail 0x274e70
void ai_set_actors_braindead(long ai_index, bool stop_thinking)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		/* The pointer and the reference match the original's code. */
		s_ai_actor_iterator *iterator_pointer = &iterator;
		s_ai_actor_iterator *const *iterator_reference = &iterator_pointer;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(*iterator_reference))
		{
			long actor_index = iterator.actor_index;
			/* The original stores this copy and never reads it. */
			volatile long stored_actor_index = actor_index;
			actor_set_braindead(actor_index, stop_thinking);
		}
	}
}

/* Stops or restarts thinking for actors controlling listed units and their immediate unit children. */
// @retail 0x274f30
void ai_set_list_braindead(long list_index, bool stop_thinking)
{
	long reference_index;
	long object_index = object_list_begin_walk_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_slot_object_view *unit = (s_slot_object_view *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
		{
			if (unit->actor_index != NONE)
				actor_set_braindead(unit->actor_index, stop_thinking);
			long child_index = unit->first_child_index;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (((1 << child->type) & k_object_unit_mask) && child->actor_index != NONE)
					actor_set_braindead(child->actor_index, stop_thinking);
				child_index = child->next_sibling_index;
			}
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Gives a scenario order to a squad or squad group. Every other index is treated as a group.
// Squads with protected orders can skip an order passed down from a group.
// @retail 0x275cb0
void ai_assign_orders(long ai_index, short order_index)
{
	long squad_index = NONE;
	long squad_group_index = NONE;

	if (!(ai_index & k_ai_type_high_bits))
		squad_index = ai_index & k_ai_index_value_mask;
	else
		squad_group_index = ai_index & k_ai_index_value_mask;

	if (order_index >= 0 && order_index < g_scenario->order_count)
	{
		if (squad_index != NONE)
			squad_set_orders(squad_index, order_index, true);
		else if (squad_group_index != NONE)
			squad_group_propagate_orders(squad_group_index, order_index, true);
	}
}

/* Tries to add a live unit to the squad with a new actor of the squad's character type.
   This requires active AI and a character defined for the squad.
   If creation fails, the old actor stays. Once the new actor takes control, failed placement
   leaves the unit without either actor. */
// @retail 0x273040
void ai_attach_unit_to_squad(long unit_index, long squad_index)
{
	s_loaded_scenario *scenario = g_scenario;

	if (g_ai_shared_state->active && unit_index != NONE && squad_index != NONE)
	{
		long squad_number = squad_index & k_ai_index_value_mask;
		if (squad_number >= 0 && squad_number < scenario->squad_count)
		{
			s_squad_placement_definition *squad = &scenario->squads[squad_number & k_ai_index_value_mask];
			if (squad->character_type_index != NONE)
			{
				s_tag_reference const *const &character = &scenario->character_references[squad->character_type_index];
				long character_index = character->tag_index;
				if (character_index != NONE)
				{
					actor_initialize_unit_controller(character_index, squad_number, unit_index,
						(bool)((squad->flags >> k_start_inactive_bit) & 1));
					squad_update_pending_statistics();
				}
			}
		}
	}
}

/* Tries to give each listed unit a new actor in the squad. All entries must be live units.
   As in ai_attach_unit_to_squad, failed creation keeps the old actor and failed placement leaves none. */
// @retail 0x2730c0
void ai_attach_list_to_squad(long list_index, long squad_index)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		ai_attach_unit_to_squad(object_index, squad_index);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Starts a walk through the squad's actors while AI is active. NONE selects the unassigned
   actors instead. The original inlines squad_begin_member_walk here. */
static inline void squad_actor_iterator_new_inlined(s_squad_actor_iterator *iterator, long squad_index)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = squad_index;
		iterator->actor_index = NONE;
		if (squad_index == NONE)
			iterator->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		else
			iterator->next_actor_index = squad_get(squad_index)->first_actor_index;
	}
}

// Set the selected squads' team and, while AI is active, that of their actors and units or swarms.
// Then refresh team and hostility data for awake actors.
// @retail 0x275b60
void ai_set_squad_team(long ai_index, short team)
{
	// The two lowest kinds of AI index are the squads and the squad groups.
	if (((dword)ai_index & k_ai_type_high_bits) <= k_squad_group_reference_flag && ai_index != NONE && team != NONE)
	{
		s_ai_squad_iterator iterator;
		s_squad_datum *squad;

		ai_squad_iterator_new(ai_index, &iterator);
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			s_squad_actor_iterator members;
			s_actor_datum *actor;

			squad->team_byte = (byte)team;
			squad_actor_iterator_new_inlined(&members, iterator.squad_index);
			while ((actor = squad_actor_iterator_next_inlined(&members)) != NULL)
			{
				// Each actor is fetched again after the iterator advances to match the original's code.
				s_actor_view *actor_view = (s_actor_view *)actor_datum_get(members.actor_index);
				actor_view->team = team;
				if (actor_view->is_swarm)
				{
					swarm_set_team(actor_view->swarm_index, team);
				}
				else if (actor_view->unit_index != NONE)
				{
					((s_unit_record *)object_header_get(actor_view->unit_index)->object)->team = team;
				}
			}
		}
		ai_refresh_prop_teams();
	}
}

// Returns the named trigger's result for the selected squad or squad group.
// A latched trigger stays true for every squad and group once any of them satisfies it.
// Returns false for an unknown trigger or any other kind of selection.
// @retail 0x275d10
bool ai_named_trigger_is_true(char const *name, long ai_index)
{
	// The fallback value false stays on the stack during the trigger lookup to match the original's code.
	volatile bool result = false;
	long trigger_index = ai_trigger_find_by_name(name);

	if (trigger_index != NONE && ai_index != NONE)
	{
		if (ai_index_get_type(ai_index) == _ai_index_type_squad)
			return ai_trigger_is_true((short)trigger_index, ai_index & k_ai_index_value_mask, NONE);
		else if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
			return ai_trigger_is_true((short)trigger_index, NONE, ai_index & k_ai_index_value_mask);
	}
	return result;
}

// Returns the selected unit count and optionally the actor count and average vitality.
// A single actor must have a unit and counts once in any mode. For squads the mode filters only
// the unit count. Each squad member, including a swarm, counts once toward average vitality.
// @retail 0x273f30
long ai_get_population_statistics(long ai_index, short population_mode, long *actor_count, real *average_vitality)
{
	long unit_total = 0;
	long actor_total = 0;
	real total_vitality = 0.0f;
	// A single actor needs a unit and counts in every mode.
	if ((short)(ai_index_get_type(ai_index) & k_ai_type_low_bits) == _ai_index_type_actor ||
		(short)(ai_index_get_type(ai_index) & k_ai_type_low_bits) == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			s_actor_datum *actor = actor_datum_get(actor_index);
			total_vitality = ai_script_object_get(actor->unit_index)->body_vitality;
			unit_total = 1;
			actor_total = 1;
		}
	}
	else
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			// The script can count swarm creatures separately or exclude them.
			switch (population_mode)
			{
			case _population_all_units:
				unit_total += squad->unit_count;
				break;
			case _population_swarm_creatures:
				unit_total += squad->swarm_creature_count;
				break;
			default:
				unit_total += squad->unit_count - squad->swarm_creature_count < 0 ?
					0 : squad->unit_count - squad->swarm_creature_count;
				break;
			}
			// Each swarm contributes once to average vitality in every mode.
			actor_total += squad->actor_count;
			total_vitality += squad->actor_count * squad->average_vitality;
		}
	}
	if (actor_count)
		*actor_count = actor_total;
	if (average_vitality)
	{
		if (actor_total > 0)
			*average_vitality = total_vitality / actor_total;
		else
			*average_vitality = 0.0f;
	}
	return unit_total;
}

// Creates or renews a campaign alliance. With eight alliances, only renewal is possible.
// Alliances between nonplayer teams cannot break over incidents. Only the player team can provoke
// a break in its alliances. Difficulty sets the timer that clears one incident at a time.
// Further damage can restart it.
// @retail 0x2742f0
void ai_create_team_alliance(short team_a, short team_b)
{
	if (team_a != NONE && team_b != NONE)
	{
		short ai_team = NONE;
		short incident_threshold = NONE;
		short incident_decay_ticks = NONE;
		bool player_alliance = false;

		if (team_a == k_ai_player_team)
			ai_team = team_b;
		else if (team_b == k_ai_player_team)
			ai_team = team_a;
		if (ai_team != NONE)
		{
			real decay_seconds[k_game_difficulty_count] =
			{
				k_easy_incident_decay_seconds,
				k_normal_incident_decay_seconds,
				k_heroic_incident_decay_seconds,
				k_legendary_incident_decay_seconds
			};
			long difficulty;

			if (g_current_game->game_mode == _game_mode_campaign_level)
				difficulty = g_current_game->difficulty;
			else
				difficulty = _game_difficulty_normal;
			player_alliance = true;
			incident_threshold = k_alliance_incident_limit;
			incident_decay_ticks = (short)ai_seconds_to_ticks_round(decay_seconds[(short)difficulty]);
		}
		game_allegiance_set(team_a, team_b, player_alliance && team_a == ai_team, player_alliance && team_b == ai_team,
			incident_threshold, incident_decay_ticks);
	}
}

// An actor that ai_load_vehicle considers for a seat, with its squared distance to the outermost vehicle.
// A vehicle entry behavior anywhere on its behavior stack gives it last priority for a seat.
// The behavior stack lists an actor's tasks from its main behavior down to its current action.
struct s_vehicle_load_candidate
{
	long actor_index;
	real distance_squared;
	bool has_entry_behavior;
};
CHECK_SIZE(s_vehicle_load_candidate, 0xc);

// The slot of the vehicle entry behavior, as ai_load_vehicle and ai_board_squad_vehicles fill it in.
// It is s_vehicle_entry_slot from actor_vehicle_slots.h with a bit field for each flag.
// Both commands clear requires_reach_check, so the approach skips the range check.
// The enter_vehicle order in command_scripts.cpp checks the range.
struct s_vehicle_enter_slot
{
	short type;
	byte unknown02[0x1c - 0x2];
	long object_index;
	short seat_index;
	byte requires_reach_check : 1;
	byte hold_position : 1;
	byte near_seat : 1;
	byte can_change_seats : 1;
	byte unknown22_4 : 1;
	byte has_vehicle_target : 1;
	byte is_scripted : 1;
	byte unknown22_7 : 1;
	byte unknown23[0x28 - 0x23];
	real near_radius;
	real far_radius;
	byte unknown30[0x40 - 0x30];
};

CHECK_SIZE(s_vehicle_enter_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_enter_slot, object_index, 0x1c);
CHECK_OFFSET(s_vehicle_enter_slot, near_radius, 0x28);

// Returns the first steering seat on this unit, or NONE. Seats on attached units are separate.
// @retail 0x274400
short vehicle_driver_seat_index(long vehicle_index)
{
	s_object_common_datum *vehicle = OBJECT_DATUM_AT(vehicle_index);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
	short result = NONE;

	// The unit definition stores the seats as an untyped array.
	for (short seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
	{
		s_unit_seat_definition *seat = &((s_unit_seat_definition *)definition->unit.seats.address)[seat_index];
		if (TEST_FIELD_BIT(seat->flags.can_steer))
		{
			result = seat_index;
			break;
		}
	}
	return result;
}

// Returns a negative value if the left actor chooses first, positive for the right or zero for a tie.
// Actors without a vehicle entry behavior choose first, then nearer actors within each group.
// @retail 0x274a10
PRIVATE int __cdecl vehicle_load_candidate_compare(void const *left, void const *right)
{
	s_vehicle_load_candidate const *left_candidate = (s_vehicle_load_candidate const *)left;
	s_vehicle_load_candidate const *right_candidate = (s_vehicle_load_candidate const *)right;

	if (left_candidate->has_entry_behavior != right_candidate->has_entry_behavior)
		return left_candidate->has_entry_behavior ? 1 : -1;
	if (right_candidate->distance_squared > left_candidate->distance_squared)
		return -1;
	if (left_candidate->distance_squared > right_candidate->distance_squared)
		return 1;
	return 0;
}

// Tries to put each selected actor in the best empty seat that fits its unit. A failed request leaves
// the seat available to later actors.
// The caller supplies a vehicle and actors with units. Candidates are the first 64 actors
// whose recorded vehicle differs from the outermost vehicle, for the first 64 seats collected.
// Actors with a vehicle entry behavior go last, nearest first in each group.
// For loading and exiting, filter_range packs the first seat filter in the low word
// and the number of filters in the high word. NONE permits any seat.
// @retail 0x274a50
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool immediate)
{
	if (ai_index != NONE && object_try_get(vehicle_index, k_object_unit_mask))
	{
		short candidate_count = 0;
		long outermost_vehicle_index = vehicle_get_outermost(vehicle_index);
		point3f position;
		s_object_seat seats[k_vehicle_seat_capacity];
		s_vehicle_load_candidate candidates[k_vehicle_load_candidate_limit];
		short seat_count;
		struct
		{
			s_vehicle_enter_slot slot;
			s_ai_actor_iterator iterator;
		} walk;

		// Include seats on units attached by the outermost vehicle's model variant.
		object_get_world_position(outermost_vehicle_index, &position);
		seat_count = unit_collect_filtered_seats(outermost_vehicle_index, filter_range, _seat_filter_any_controls,
			_seat_filter_empty, seats, NUMBEROF(seats));
		if (seat_count > 0)
		{
			s_actor_datum *actor;

			// This excludes the outermost vehicle's riders and its own actor. Riders of other vehicles qualify.
			ai_actor_iterator_new(ai_index, &walk.iterator);
			while ((actor = ai_actor_iterator_next(&walk.iterator)) != NULL)
			{
				if (actor->vehicle_index != outermost_vehicle_index && candidate_count < NUMBEROF(candidates))
				{
					vector3f to_vehicle;

					candidates[candidate_count].actor_index = walk.iterator.actor_index;
					vector3d_from_points3d(&actor->position, &position, &to_vehicle);
					candidates[candidate_count].distance_squared = length_sq3f(&to_vehicle);
					candidates[candidate_count].has_entry_behavior =
						actor_behavior_find_level(walk.iterator.actor_index, _behavior_vehicle_enter) != NONE;
					candidate_count++;
				}
			}

			qsort(candidates, candidate_count, sizeof(s_vehicle_load_candidate), vehicle_load_candidate_compare);

			// Each successful request takes its seat out of consideration.
			for (short candidate_index = 0; candidate_index < candidate_count; candidate_index++)
			{
				s_vehicle_load_candidate *candidate = &candidates[candidate_index];
				s_actor_datum *candidate_actor = actor_datum_get(candidate->actor_index);
				real best_score = 0.0f;
				short best_seat_index = NONE;

				for (short seat_index = 0; seat_index < seat_count; seat_index++)
				{
					s_object_seat *seat = &seats[seat_index];

					if (seat->object_index != NONE && seat->seat_index != NONE &&
						unit_is_seat_compatible(candidate_actor->unit_index, seat->object_index, seat->seat_index))
					{
						real score;

						if (TEST_FIELD_BIT(seat->definition->flags.can_steer))
							score = k_load_driver_score;
						else if (TEST_FIELD_BIT(seat->definition->flags.controls_weapon))
							score = k_load_gunner_score;
						else
						{
							score = k_load_passenger_score;
							if (TEST_FIELD_BIT(seat->definition->flags.is_boarding_seat))
								score = k_load_boarding_score;
						}

						if (score > best_score)
						{
							best_score = score;
							best_seat_index = seat_index;
						}
					}
				}

				if (best_seat_index != NONE)
				{
					s_object_seat *seat = &seats[best_seat_index];
					s_slot_object_view *unit = object_get(candidate_actor->unit_index);
					bool success;

					// Ask riders changing units to leave, then try entry without waiting.
					if (unit->parent_index != NONE && unit->seat_index != NONE && unit->parent_index != seat->object_index)
						unit_request_by_type(candidate_actor->unit_index,
							immediate ? _unit_request_vehicle_exit_immediate : _unit_request_vehicle_exit);

					// Immediate boarding skips the approach and entry animation.
					if (immediate)
					{
						s_unit_request request;

						request.type = _unit_request_vehicle_entry;
						request.vehicle_entry.object_index = seat->object_index;
						request.vehicle_entry.seat_index = seat->seat_index;
						request.vehicle_entry.skips_entry_animation = true;
						request.vehicle_entry.forces_seat_entry = false;
						success = unit_request_dispatch(candidate_actor->unit_index, &request);
					}
					else
					{
						memset(&walk.slot, 0, sizeof(walk.slot));
						walk.slot.seat_index = seat->seat_index;
						walk.slot.near_radius = k_real_max;
						walk.slot.far_radius = k_real_max;
						walk.slot.object_index = seat->object_index;
						walk.slot.requires_reach_check = false;
						walk.slot.can_change_seats = false;
						walk.slot.has_vehicle_target = true;
						walk.slot.is_scripted = true;
						success = actor_behavior_start_at_level(candidate->actor_index, _behavior_vehicle_enter,
							(s_slot *)&walk.slot, k_vehicle_entry_level);
					}

					if (success)
					{
						seat->object_index = NONE;
						seat->seat_index = NONE;
					}
				}
			}
		}
	}
}

// Requests a vehicle exit for selected actors with both a unit and a vehicle.
// Only a filter requires a matching seat. Without one, even an actor whose unit
// is itself the vehicle gets a request.
// @retail 0x274da0
void ai_exit_vehicles(long ai_index, long filter_range)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	actor = ai_actor_iterator_next(&iterator);
	if (actor)
	{
		bool all_seats = filter_range == NONE;

		do
		{
			bool unload = all_seats;

			if (!unload && actor->vehicle_index != NONE)
			{
				s_slot_object_view *unit = object_get(actor->unit_index);

				if (unit->parent_index != NONE && unit->seat_index != NONE)
					unload = unit_seat_is_allowed(filter_range, unit->parent_index, unit->seat_index);
			}

			if (unload && actor->vehicle_index != NONE && actor->unit_index != NONE)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = _unit_request_vehicle_exit;
				unit_request_dispatch(actor->unit_index, &request);
			}

			actor = ai_actor_iterator_next(&iterator);
		} while (actor);
	}
}

// Returns the selected grenade's settings from the character or its parents,
// or NULL without a unit, selection or match.
inline s_character_grenade_settings *actor_get_grenade_properties(long actor_index)
{
	s_character_grenade_settings *result = NULL;
	s_actor_datum *actor = &((s_actor_datum *)g_actors->data)[actor_index & k_record_pool_index_mask];
	if (actor->unit_index != NONE)
	{
		short grenade_index = UNIT_RECORD_AT(actor->unit_index)->current_grenade_index;
		// The character lookup returns an untyped pointer to the matching settings.
		if (grenade_index != NONE)
			result = (s_character_grenade_settings *)character_grenade_settings_get(actor->character_index, grenade_index);
	}
	return result;
}

// Returns the supply of the selected grenade type, or zero if none is selected.
inline short unit_get_current_grenade_count(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	short grenade_index = unit->current_grenade_index;
	short count;
	if (grenade_index != NONE)
		count = unit->grenade_counts[grenade_index];
	else
		count = 0;
	return count;
}

// Adds grenades and switches both the current and next selection to that type.
inline void unit_add_grenades(long unit_index, short grenade_type, char count)
{
	UNIT_RECORD_AT(unit_index)->grenade_counts[grenade_type] += count;
	// Read the unit again after changing the count, as in the original.
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	unit->next_grenade_index = (char)grenade_type;
	unit->current_grenade_index = (char)grenade_type;
}

// Draw from [lower, upper) using the same seed as the simulation.
inline short ai_random_range(short lower, short upper)
{
	g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * k_random_multiplier + k_random_increment;
	return lower + (short)(((upper - lower) * (g_random_seeds->deterministic_seed >> k_random_result_shift)) >>
		k_random_result_shift);
}

/* Restore the selected units' health and shields. Top up their current grenade type to a random
   count within the character's limits if the character defines them. A larger supply stays intact. */
// @retail 0x2758b0
void ai_restore_vitality_and_grenades(long ai_index)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long unit_index = actor->unit_index;
		if (unit_index != NONE)
		{
			s_character_grenade_settings *grenades = actor_get_grenade_properties(iterator.actor_index);
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);

			unit->body_vitality = unit->maximum_body_vitality > 0.0f ? 1.0f : 0.0f;
			unit->shield_vitality = unit->maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
			if (grenades)
			{
				short count = ai_random_range(grenades->minimum_count, grenades->maximum_count + 1);
				short current_count = unit_get_current_grenade_count(actor->unit_index);
				if (current_count < count)
					/* The volatile read matches the original's code, which reads the unit index again here. */
					unit_add_grenades(((volatile s_actor_datum *)actor)->unit_index, grenades->grenade_type,
						(char)(count - current_count));
			}
		}
	}
}

// Sets or clears the flag that keeps squads awake outside visible clusters in the loaded level section.
// A cluster is a region of the level that the game can activate separately. The command requires
// active AI. With the flag clear, members in visible clusters or orders can still keep a squad awake.
// @retail 0x275a50
void ai_squads_set_always_active(long ai_index, bool always_active)
{
	if (g_ai_shared_state->active && ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			if (always_active)
				squad->is_always_active = true;
			else
				squad->is_always_active = false;
		}
	}
}

// Sets or clears unassigned_actor_flag on the unit's actor only while it is on the unassigned list.
// Leaving the list clears the flag. Nothing in src/ reads it by name, so its effect is unknown.
// @retail 0x275ad0
void ai_set_unassigned_actor_flag(long unit_index, bool enabled)
{
	if (unit_index != NONE)
	{
		long actor_index = ((s_unit_record *)ai_script_object_get(unit_index))->actor_index;
		if (actor_index != NONE)
		{
			s_actor_datum *actor = actor_datum_get(actor_index);
			if (actor->is_unassigned)
				actor->unassigned_actor_flag = enabled;
		}
	}
}

/* Returns the vehicle directly above the actor's unit in the attachment hierarchy, or NONE.
   Only actor and starting location indices can name a unit here. The actor must have a unit. */
// @retail 0x275e20
long ai_find_current_transport(long ai_index)
{
	long vehicle_index = NONE;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			s_actor_datum *actor = (s_actor_datum *)datum_get_inlined(g_actors, actor_index);
			if (actor)
			{
				long parent_index = ai_script_object_get(actor->unit_index)->parent_index;
				if (parent_index != NONE && ai_script_object_get(parent_index)->object_type == _object_kind_vehicle)
				{
					vehicle_index = parent_index;
				}
			}
		}
	}
	return vehicle_index;
}

// Enable or disable aggressive pursuit for each selected actor.
// @retail 0x275b20
void ai_set_aggressive_pursuit(long ai_index, bool enable)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;

		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			actor_set_aggressive_pursuit(iterator.actor_index, enable);
	}
}

/* Returns the sum of the selected squads' spawn counts, cut to 16 bits.
   The casts match the original's code. */
// @retail 0x275d70
short ai_get_spawn_count(long ai_index)
{
	long result = 0;
	s_ai_squad_iterator iterator;
	ai_squad_iterator_new_inline(&iterator, ai_index);
	s_squad_datum *squad;
	while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		*(short *)&result += squad->spawn_count;
	return *(short *)&result;
}

// A view of a unit that names only the mask of seats blocked by scripts, one bit per seat for seats 0 to 31.
// An actor that ignores other actors' reservations still respects these blocks and reentry delays.
// Player reservations apply only to actors whose team is set and is not hostile to the player team.
// The all-seats assignment uses a signed long for the seat mask to match the original's code.
// Single-seat changes use the same signed mask. The slot view declares blocked_seats unsigned.
struct s_ai_script_seat_unit
{
	byte unknown000[0x3b0];
	long blocked_seats;
};
CHECK_OFFSET(s_ai_script_seat_unit, blocked_seats, offsetof(s_slot_object_view, blocked_seats));

// Block or reopen the first vehicle seat with the given label and return true if found.
// The search covers the first 64 seats, each unit before the units its model variant attaches.
// Dead units contribute no seats of their own.
// @retail 0x275eb0
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool block_seat)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[k_vehicle_seat_capacity];
		short count = 0;
		unit_collect_seats(vehicle_index, seats, &count, k_vehicle_seat_capacity);
		for (short i = 0; i < count; i++)
		{
			s_object_seat *seat = &seats[i];
			if (seat->definition->label == seat_label && object_header_get(seat->object_index)->type == _object_kind_vehicle)
			{
				s_ai_script_seat_unit *unit = (s_ai_script_seat_unit *)object_header_get(seat->object_index)->object;
				if (block_seat)
					unit->blocked_seats |= 1 << seat->seat_index;
				else
					unit->blocked_seats &= ~(1 << seat->seat_index);
				result = true;
				break;
			}
		}
	}
	return result;
}

// Blocks or reopens all seats of a vehicle and of the vehicles that its model variant attaches.
// Returns true unless vehicle_index is NONE, even if no seat is found.
// Only vehicles represented among the first 64 seats are affected.
// @retail 0x275fc0
bool ai_set_all_seats_reserved(long vehicle_index, bool block_seats)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[k_vehicle_seat_capacity];
		short count = 0;
		unit_collect_seats(vehicle_index, seats, &count, k_vehicle_seat_capacity);
		long object_index = NONE;
		if (count > 0)
		{
			s_object_seat *seat = seats;
			for (short i = count; i > 0; i--, seat++)
			{
				if (object_index != seat->object_index)
				{
					s_object_header_view *header = object_header_get(seat->object_index);
					if (header->type == _object_kind_vehicle)
						((s_ai_script_seat_unit *)header->object)->blocked_seats = block_seats ? NONE : 0;
					object_index = seat->object_index;
				}
			}
		}
		result = true;
	}
	return result;
}

// Returns the highest alert level among the selected actors, or zero if there are none.
// @retail 0x276050
short ai_get_maximum_alertness(long ai_index)
{
	short highest_alertness = k_alert_inactive;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->alert_state > highest_alertness)
			highest_alertness = actor->alert_state;
		actor = ai_actor_iterator_next(&iterator);
	}
	return highest_alertness;
}

/* Plays a sound and returns its duration in seconds times wait_scale, or zero on failure.
   The sound can play without a unit. A script requests a wait in rounded game ticks.
   The order stores a signed 16-bit count. A negative timer never expires. Swarms cannot
   start the wait. Without a script, the signed low 16 bits replace a shorter firing delay. */
// @retail 0x2760a0
real ai_play_sound_and_wait(long actor_index, long command_script_instance_index, long label,
	long sound_index, real wait_scale, real sound_scale)
{
	real duration;
	// The sound routine takes the address of its duration output as a long.
	sound_impulse_slot_play_permutation(sound_index, actor_datum_get(actor_index)->unit_index, sound_scale,
		g_sound_source_default_gain, g_sound_source_default_gain, label, (long)&duration);

	real seconds = duration * wait_scale;
	real exact_ticks = (real)g_game_time_globals->ticks_per_second * seconds;
	/* From here on duration holds the ticks as a whole number. */
	__asm
	{
		fld exact_ticks
		fistp duration
	}

	if (command_script_instance_index != NONE)
	{
		s_command_script *script = command_script_get(command_script_instance_index);
		real wait_ticks = (real)*(long *)&duration;
		script->type = _script_order_wait;
		script->primary_argument = wait_ticks;
	}
	else
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long ticks = *(long *)&duration;
		if (actor->fire_inhibit_ticks < (short)ticks)
			actor->fire_inhibit_ticks = (short)ticks;
	}
	return seconds;
}

// Plays the first actor's line and returns its length in script ticks (30 per second), or zero for silence.
// The signed low 16 bits of the length in game ticks can extend the firing delay.
// @retail 0x276160
short ai_play_vocalization(long ai_index, long line_name)
{
	real duration = 0.0f;
	if (line_name != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			real seconds;
			ai_dialogue_play_actor_line(line_name, iterator.actor_index, NONE, &seconds);
			if (seconds > g_math_real_zero)
				duration = seconds;
		}
	}
	return (short)real_to_long(duration * k_script_ticks_per_second);
}

// A walk over the prop references of one actor.
struct s_ai_actor_prop_iterator
{
	long index;
	long next;
};

/* Starts a walk through the actor's prop references. Each reference links the actor to its
   group's record of an object or swarm. The original inlines actor_prop_iterator_begin here
   and actor_prop_iterator_step in actor_prop_iterator_next. */
static inline void actor_prop_iterator_new(long actor_index, s_ai_actor_prop_iterator *iterator)
{
	s_actor_view *actor = &((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask];
	iterator->next = actor->first_prop_ref_index;
}

// Returns the next reference on this actor's list, or NULL at the end.
static inline s_prop_ref *actor_prop_iterator_next(s_ai_actor_prop_iterator *iterator)
{
	s_prop_ref *reference = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		reference = &((s_prop_ref *)g_prop_references->data)[index & k_record_pool_index_mask];
		iterator->index = index;
		iterator->next = reference->next_index;
	}

	return reference;
}

// Play the first selected actor's line and return its length in script ticks, or zero for silence.
// The signed low 16 bits of the length in game ticks can extend the firing delay.
// Even if playback fails, a line other than NONE requests a two-second look at the highest
// rated player. The score favors players perceived or just lost and gives nearby players a bonus.
// @retail 0x2761d0
short ai_speak_to_player(long ai_index, long line_name)
{
	real duration = 0.0f;
	if (line_name != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			long actor_index = iterator.actor_index;
			real best_rating = 0.0f;
			long best_reference_index = NONE;
			real seconds = 0.0f;

			ai_dialogue_play_actor_line(line_name, actor_index, NONE, &seconds);
			if (seconds > g_math_real_zero)
				duration = seconds;

			// Score only references to players, keeping the first one on a tie.
			s_actor_view *actor = &((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask];
			s_ai_actor_prop_iterator prop_iterator;
			s_prop_ref *reference;

			actor_prop_iterator_new(actor_index, &prop_iterator);
			while ((reference = actor_prop_iterator_next(&prop_iterator)) != NULL)
			{
				s_ai_prop *prop = &((s_ai_prop *)g_props->data)[reference->prop_index & k_record_pool_index_mask];
				if (prop->is_player_controlled)
				{
					real rating = k_player_gaze_base_score;
					if (reference->state >= _prop_perceived && reference->state <= _prop_just_lost)
						rating = k_player_gaze_perceived_score;
					if (k_player_gaze_bonus_range > reference->distance)
						rating = k_player_gaze_bonus_range - reference->distance + rating;
					if (rating > best_rating)
					{
						best_rating = rating;
						best_reference_index = prop_iterator.index;
					}
				}
			}

			// Let a higher priority gaze request keep control.
			if (best_reference_index != NONE)
			{
				s_prop_ref *listener = &((s_prop_ref *)g_prop_references->data)[best_reference_index & k_record_pool_index_mask];
				if (actor->override_priority <= k_script_gaze_priority)
				{
					actor->override_ticks = (short)ai_seconds_to_ticks_round(k_script_gaze_seconds);
					actor->override_direction_type = _actor_direction_object;
					actor->override_target_index = listener->object_index;
					actor->override_priority = k_script_gaze_priority;
				}
			}
		}
	}
	return (short)real_to_long(duration * k_script_ticks_per_second);
}

/* Returns the first occupied player slot at or after index.
   Returns NONE for a negative index or if no occupied slot remains.
   The original inlines this search and the iterator step in player_iterator_next. */
static inline long player_data_next_index(s_record_pool *pool, long index)
{
	if (index >= 0 && index < pool->high_water_index)
	{
		long count = pool->high_water_index;
		dword *occupied = pool->bitmap;
		do
		{
			if (occupied[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
				return index;
			index++;
		} while (index < count);
	}
	return NONE;
}

// Returns the next player record and rebuilds its index from the generation and slot, or returns NULL.
static inline byte *player_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = player_data_next_index(pool, iterator->index + 1);
	byte *record;

	if (index != NONE)
	{
		record = pool->data + pool->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_player_datum *)record)->identifier << k_high_word_shift) | index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		record = NULL;
	}
	return record;
}

// Returns the nearest player unit by recorded distance, skipping unnoticed references.
// If none qualifies, the actor compares its head position with each player's head marker.
// Returns NONE if no player unit is found.
// @retail 0x276dd0
long actor_find_player_to_watch(long actor_index)
{
	real best_distance = k_real_max;
	long nearest_unit_index = NONE;
	s_actor_view *actor = &((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask];
	s_ai_actor_prop_iterator iterator;
	s_prop_ref *reference;

	actor_prop_iterator_new(actor_index, &iterator);
	while ((reference = actor_prop_iterator_next(&iterator)) != NULL)
	{
		if (reference->state >= _prop_perceived)
		{
			s_ai_prop *prop = &((s_ai_prop *)g_props->data)[reference->prop_index & k_record_pool_index_mask];
			if (prop->is_player_controlled && best_distance > reference->distance)
			{
				nearest_unit_index = reference->object_index;
				best_distance = reference->distance;
			}
		}
	}

	// A parent can supply the head marker. Otherwise a missing marker gives the unit's first node.
	if (nearest_unit_index == NONE)
	{
		real best_distance_squared = k_real_max;
		s_record_pool_iterator player_cursor;
		s_player_datum *player;

		player_cursor.data = g_player_records;
		player_cursor.index = NONE;
		while ((player = (s_player_datum *)player_iterator_next(&player_cursor)) != NULL)
		{
			if (player->unit_index != NONE)
			{
				s_object_marker marker;
				object_find_markers(player->unit_index, _marker_head, &marker, 1, false);
				point3f position = marker.matrix.position;
				vector3f head_offset;
				vector3d_from_points3d(&position, &actor->head_position, &head_offset);
				real distance_squared = length_sq3f(&head_offset);
				if (best_distance_squared > distance_squared)
				{
					nearest_unit_index = player->unit_index;
					best_distance_squared = distance_squared;
				}
			}
		}
	}

	return nearest_unit_index;
}

// Ask a peeking unit to return to the matching cover pose and return true if it accepts.
// The zeroed cover mode selects the pose from the current peek animation.
PRIVATE inline bool unit_request_cover_from_peek(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_take_cover;
	return unit_request_dispatch(unit_index, &request);
}

// Asks the selected actor's unit to take a cover pose and returns whether it accepts.
// The selection must name a single actor whose unit is peeking.
// @retail 0x276380
bool ai_request_cover_pose(long ai_index)
{
	bool result = false;
	long actor_index = ai_index_resolve_actor(ai_index);
	if (actor_index != NONE)
	{
		result = unit_request_cover_from_peek(actor_datum_get(actor_index)->unit_index);
	}
	return result;
}

/* Returns true if the named flock belongs to the loaded level section and creation succeeds. */
// @retail 0x2763f0
bool flock_create_by_name(long name)
{
	// The fallback value false stays on the stack during the flock lookup to match the original's code.
	volatile bool result = false;
	short definition_index = flock_definition_find(name);
	// The flock view names the block at unknown350 in s_loaded_scenario.
	if (definition_index != NONE &&
		((s_scenario_flocks_view *)g_scenario)->flocks[definition_index].bsp_index == g_scenario_loaded_structure)
	{
		return flock_create_from_definition(definition_index);
	}
	return result;
}

/* Appends a command script to each selected actor's queue if space permits. */
// @retail 0x276440
void ai_enqueue_command_script(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_enqueue(iterator.actor_index, script_index, NONE);
}

// Tries to put the script first in each selected actor's queue.
// A successful push suspends a running order. The actor retries it on resumption.
// If it cannot restart, the script can issue another order.
// @retail 0x276480
void ai_push_command_script(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_push(iterator.actor_index, script_index, NONE);
}

// Requests a new script in place of each selected actor's queue. When an actor's own script
// requests replacement, its old entries are marked for removal at the next queue update.
// Other actors lose their old entries immediately. Old scripts are lost even if allocation fails.
// @retail 0x2764c0
void ai_replace_command_scripts(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_replace_queue(iterator.actor_index, script_index, NONE);
}

/* Returns true if the first actor of each of two selections is found and the shared command
   script record and thread are created. The call can succeed even if neither actor gets the script. */
// @retail 0x276500
bool joint_command_script_start_pair(short script_index, long first_ai_index, long second_ai_index)
{
	long actor_indices[2];
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(first_ai_index, &iterator);
	if (ai_actor_iterator_next(&iterator))
	{
		actor_indices[0] = iterator.actor_index;
		ai_actor_iterator_new(second_ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			actor_indices[1] = iterator.actor_index;
			return joint_command_script_start(NONE, script_index, actor_indices, (long)NUMBEROF(actor_indices));
		}
	}
	return false;
}

/* Returns true if the first actor of each of three selections is found and the shared command
   script record and thread are created. The call can succeed even if no actor gets the script. */
// @retail 0x276560
bool joint_command_script_start_trio(short script_index, long first_ai_index, long second_ai_index, long third_ai_index)
{
	long actor_indices[3];
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(first_ai_index, &iterator);
	if (ai_actor_iterator_next(&iterator))
	{
		actor_indices[0] = iterator.actor_index;
		ai_actor_iterator_new(second_ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			actor_indices[1] = iterator.actor_index;
			ai_actor_iterator_new(third_ai_index, &iterator);
			if (ai_actor_iterator_next(&iterator))
			{
				actor_indices[2] = iterator.actor_index;
				return joint_command_script_start(NONE, script_index, actor_indices, (long)NUMBEROF(actor_indices));
			}
		}
	}
	return false;
}

/* The squared distance between two points. The order of the terms matches the original's code. */
inline real ai_distance_squared3d(point3f const *first, point3f const *second)
{
	vector3f offset;
	offset.i = first->x - second->x;
	offset.j = first->y - second->y;
	offset.k = first->z - second->z;
	return offset.j * offset.j + (offset.i * offset.i + offset.k * offset.k);
}

/* Returns true if the center of any player unit's bounds is closer to a selected actor
   than the absolute value of distance. A distance exactly equal to the limit does not count. */
// @retail 0x2765e0
bool ai_has_player_in_range(long ai_index, real distance)
{
	real distance_squared = distance * distance;
	bool result = false;
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		s_record_pool_iterator player_cursor;
		s_player_datum *player;

		player_cursor.data = g_player_records;
		player_cursor.index = NONE;
		while ((player = (s_player_datum *)player_iterator_next(&player_cursor)) != NULL)
		{
			if (player->unit_index != NONE)
			{
				point3f *center = &OBJECT_DATUM_AT(player->unit_index)->bounds_center;
				if (distance_squared > ai_distance_squared3d(center, &actor->position))
				{
					result = true;
					break;
				}
			}
		}
		if (result)
			break;
	}
	return result;
}

// A view of a joint command script that names only its scene index. The full record is s_joint_cs_datum
// in command_scripts.cpp. The index is NONE for a joint script without a scene. Only a scene supplies named roles.
struct s_ai_script_joint
{
	byte unknown00[8];
	short scene_index;
	byte unknown0a[0x8c - 0xa];
};

CHECK_SIZE(s_ai_script_joint, 0x8c);

// Tries to transfer the script thread to the first selected actor unless it is the current actor.
// The mode replaces the queue or adds a fresh instance at the front or back.
// The new instance gets default settings but inherits the follower flag in a joint script.
// The old instance gets the order to end first, even if no new actor is found, the mode is invalid
// or allocation fails.
// @retail 0x276860
void command_script_transfer_to_actor(long ai_index, short mode)
{
	long command_script_instance_index = g_command_script_current_index;
	if (command_script_instance_index != NONE)
	{
		command_script_get(command_script_instance_index)->type = _script_order_end;

		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator) && g_command_script_current_actor_index != iterator.actor_index)
			command_script_transfer(command_script_instance_index, mode,
				g_command_script_current_actor_index, iterator.actor_index);
	}
}

/* Selects the actor in the named scene role to lead the joint script. The leader's copy runs the shared thread.
   Unknown roles and roles beyond the participant count leave the leader unchanged.
   If the actor has already left the joint script, its script index is NONE and the joint script ends.
   If the script pool was full, the participant's actor and script indices stay zero.
   Zero passes the index test. The role becomes the leader, and the game clears the follower
   flag on script pool slot zero, even though the intended actor has no copy. */
// @retail 0x2768d0
void joint_command_script_select_role(long role_name)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);
		long joint_index = script->joint_index;

		script->type = _script_order_select_joint_role;
		if (joint_index != NONE)
		{
			// The lookup stays expanded here for the original compiler. joint_cs_get uses the full record.
			s_ai_script_joint *joint = (s_ai_script_joint *)(g_joint_command_scripts->data +
				(joint_index & k_record_pool_index_mask) * sizeof(s_ai_script_joint));

			if (joint->scene_index != NONE)
			{
				s_loaded_scenario *scenario = g_scenario;

				if (joint->scene_index >= 0 && joint->scene_index < scenario->ai_scene_count)
				{
					s_ai_scene *scene = &scenario->ai_scenes[joint->scene_index];
					short participant_index = NONE;

					if (role_name != NONE)
					{
						for (short i = 0; i < scene->role_count; i++)
						{
							if (scene->roles[i].name == role_name)
							{
								participant_index = i;
								break;
							}
						}
					}
					if (participant_index != NONE)
						joint_command_script_set_leader(participant_index, joint_index);
				}
			}
		}
	}
}

// Return true if any selected actor has this command script as its active script.
// The script can be active before its thread runs.
// @retail 0x2766f0
bool ai_is_command_script_running(long ai_index, long script_definition_index)
{
	bool result = false;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->active_command_script_index != NONE &&
			command_script_get(actor->active_command_script_index)->script_index == script_definition_index)
		{
			result = true;
			break;
		}
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

// Checks whether any selected actor has the named command script in its queue, including a running script.
// @retail 0x276770
bool ai_has_command_script_queued(long ai_index, long script_definition_index)
{
	bool result = false;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		long command_script_instance_index = actor->first_command_script_index;
		while (command_script_instance_index != NONE)
		{
			s_command_script *script = command_script_get(command_script_instance_index);
			if (script->script_index == script_definition_index)
			{
				result = true;
				break;
			}
			command_script_instance_index = script->next_index;
		}
		if (result)
			break;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

// Counts the command scripts in the selected actor's queue. Squad and group selections return zero.
// @retail 0x2767f0
short ai_command_script_count(long ai_index)
{
	short count = 0;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			long command_script_instance_index = actor_datum_get(actor_index)->first_command_script_index;
			while (command_script_instance_index != NONE)
			{
				command_script_instance_index = command_script_get(command_script_instance_index)->next_index;
				count++;
			}
		}
	}
	return count;
}

// Sets an order for the current actor to move to a script point and stop there.
// The high word names the point set and the low word names the point.
// @retail 0x276990
void command_script_move_to_point(long point_reference)
{
	long command_script_instance_index = g_command_script_current_index;
	if (command_script_instance_index != NONE)
	{
		s_command_script *script = command_script_get(command_script_instance_index);
		script->type = _script_order_move_to;
		script->reference = point_reference;
		script->primary_argument = 0.0f;
	}
}

// Sets an order for the current actor to move to the nearest point in the specified set, measured in world space.
// The point named in the reference does not matter.
// @retail 0x2769d0
void command_script_move_to_nearest(long point_reference)
{
	if (g_command_script_current_actor_index != NONE)
	{
		s_loaded_scenario *scenario = g_scenario;
		if (scenario->scripting_data_count > 0)
		{
			s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
			short point_set_index = (short)(point_reference >> k_high_word_shift);
			if (point_set_index >= 0 && point_set_index < scenario->scripting_data->point_set_count)
			{
				real best_distance_squared = k_real_max;
				short nearest_point_index = NONE;
				// Keep the second scenario lookup here for the original compiler.
				s_scenario_point_set *point_set =
					&g_scenario->scripting_data->point_sets[point_set_index];
				for (short point_index = 0; point_index < point_set->point_count; point_index++)
				{
					s_path_node_position *point = &point_set->points[point_index].position;
					real distance_squared = path_point_world_distance_squared(point, &actor->position);
					if (best_distance_squared > distance_squared)
					{
						best_distance_squared = distance_squared;
						nearest_point_index = point_index;
					}
				}
				if (nearest_point_index != NONE)
					command_script_move_to_point((point_set_index << k_high_word_shift) | (word)nearest_point_index);
			}
		}
	}
}

/* Starts an animation on the current actor's unit and requests a wait. The time left
   on the scripted base animation is multiplied by scale and rounded to game ticks.
   The order stores a signed 16-bit timer. A negative timer never expires. A failed
   animation start gives a zero-tick wait. Swarms cannot start a wait. */
// @retail 0x2772b0
void __stdcall command_script_play_animation(long animation_graph_index, long animation_name, real scale, bool interpolate)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);
		s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
		real wait_ticks = 0.0f;

		long unit_index = actor->unit_index;
		if (unit_start_scripted_animation(unit_index, animation_graph_index, animation_name, interpolate, NONE, false))
		{
			real seconds_left = unit_scripted_animation_get_time_left(actor->unit_index);
			real scaled_seconds = seconds_left * scale;
			wait_ticks = (real)real_to_long((real)g_game_time_globals->ticks_per_second * scaled_seconds);
		}
		script->type = _script_order_wait;
		script->primary_argument = wait_ticks;
	}
}

/* Ends scripted playback on the current actor's unit only if the base animation is scripted.
   The volatile read is here to match the original's code. */
// @retail 0x277380
void command_script_stop_animation(void)
{
	if (g_command_script_current_index != NONE)
	{
		s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
		long unit_index = *(volatile long *)&actor->unit_index;
		if (unit_has_scripted_base_animation(unit_index))
			unit_end_scripted_animation(unit_index, _string_id_current);
	}
}

/* Holds the actor's unit index and the new pose for the root of its attachment hierarchy.
   The facing point and the up vector share storage, as in the original's code. */
struct s_command_script_teleport_pose
{
	volatile long unit_index;
	vector3f forward;
	union
	{
		point3f facing_point;
		vector3f up;
	} facing_point_or_up;
	point3f destination;
};

// Returns a script point by its packed reference. The high word selects the set and the low word the point.
inline s_path_node_position *scenario_point_get(long point_reference)
{
	s_loaded_scenario *scenario = g_scenario;
	return &scenario->scripting_data->point_sets[(point_reference >> k_high_word_shift) & k_point_reference_mask]
		.points[point_reference & k_point_reference_mask].position;
}

/* Move the root of the current actor's attachments to one script point facing another.
   Both points must be valid. Only flyers tilt. The move stands even if the request
   to hold position fails. In forward flight, a moving actor gets its position as a point
   to fly through instead. */
// @retail 0x2773d0
void command_script_teleport_actor(long point_reference, long facing_point_reference)
{
	if (g_command_script_current_actor_index != NONE && command_script_point_is_valid(point_reference))
	{
		// The behavior view supplies the flying flag.
		s_actor_view *actor = (s_actor_view *)actor_datum_get(g_command_script_current_actor_index);
		s_command_script_teleport_pose pose;
		pose.unit_index = actor->unit_index;

		path_point_get_world_position(scenario_point_get(point_reference), &pose.destination);
		// The pose holds the unit index during the destination lookup to match the original's code.
		long unit_index = pose.unit_index;
		object_get_facing_vector(unit_index, &pose.forward);
		if (command_script_point_is_valid(facing_point_reference))
		{
			s_loaded_scenario *scenario = g_scenario;
			// The original compiler needs the second point lookup written out here.
			s_path_node_position *facing = &scenario->scripting_data->point_sets[
				(facing_point_reference >> k_high_word_shift) & k_point_reference_mask]
				.points[facing_point_reference & k_point_reference_mask].position;
			path_point_get_world_position(facing, &pose.facing_point_or_up.facing_point);
			vector3d_from_points3d(&pose.destination, &pose.facing_point_or_up.facing_point, &pose.forward);
			if (actor->flying)
			{
				if (vector3f_normalize_get_length(&pose.forward) == g_math_real_zero)
					object_get_facing_vector(unit_index, &pose.forward);
				vector3f_get_up_for_forward(&pose.forward, &pose.facing_point_or_up.up);
			}
			else
			{
				pose.forward.k = 0.0f;
				// Ground units turn in the horizontal plane. Normalize only the first two components.
				if (normalize2d(&pose.forward.xy) == 0.0f)
				{
					object_get_facing_vector(unit_index, &pose.forward);
					pose.forward.k = 0.0f;
					if (normalize2d(&pose.forward.xy) == g_math_real_zero)
						pose.forward = *g_real_math_forward3d;
				}
				pose.facing_point_or_up.up = *g_real_math_up3d;
			}

			long object_index = object_get_root(unit_index);
			object_set_position_and_axes(object_index, &pose.destination, &pose.forward,
				&pose.facing_point_or_up.up, NULL, false);
			object_reset_for_teleport(object_index);
			actor_hold_position(g_command_script_current_actor_index);
		}
	}
}

// Sends the actor toward an object. The script waits until the actor is closer than
// the absolute value of stop_distance or loses the target. Swarms cannot start this order.
// The target must come within the absolute value of acquisition_radius. NONE selects the nearest player in range.
// After arrival, follow_radius limits new goals around the path point saved on first arrival.
// That point can be on the ground or move with an object. Leaving the radius does not cancel pursuit.
// @retail 0x276b40
void command_script_approach_object(long object_index, real stop_distance, real acquisition_radius, real follow_radius)
{
	if (g_command_script_current_index != NONE)
	{
		long command_script_instance_index = g_command_script_current_index;
		s_command_script *script = command_script_get(command_script_instance_index);

		command_script_clear_follow_target(command_script_instance_index);
		script->stop_distance_squared = stop_distance * stop_distance;
		script->acquisition_radius_squared = acquisition_radius * acquisition_radius;
		script->type = _script_order_follow;
		script->is_follow_pending = true;
		script->waits_for_arrival = true;
		script->follow_target_index = object_index;
		script->follow_radius_squared = follow_radius * follow_radius;

		if (object_index != NONE)
		{
			s_command_script *aim_script = command_script_get(command_script_instance_index);

			// The volatile writes preserve the original stores before the look target is set.
			((s_command_script volatile *)aim_script)->has_aim_target = true;
			((s_command_script volatile *)aim_script)->has_look_target = false;
			((s_command_script volatile *)aim_script)->lowers_weapon = false;
			aim_script->aim_target_type = _script_target_object;
			aim_script->aim_target_index = object_index;
			// Setting the look target uses a second script lookup to match the original's code.
			s_command_script *look_script = command_script_get(command_script_instance_index);
			look_script->has_look_target = true;
			look_script->look_target_type = _script_target_object;
			look_script->look_target_index = object_index;
			aim_script->should_face_target = true;
			aim_script->lowers_weapon = true;
		}
	}
}

/* Sets an order to follow the nearest player within the acquisition radius and makes the script wait for arrival
   or loss of the target. */
// @retail 0x276cc0
void command_script_approach_nearest_player(real stop_distance, real acquisition_radius, real follow_radius)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);

		command_script_clear_follow_target(g_command_script_current_index);
		script->stop_distance_squared = stop_distance * stop_distance;
		script->acquisition_radius_squared = acquisition_radius * acquisition_radius;
		script->type = _script_order_follow;
		script->is_follow_pending = true;
		script->waits_for_arrival = true;
		script->follow_target_index = NONE;
		script->follow_radius_squared = follow_radius * follow_radius;
	}
}

/* Returns true if the observer selection names this squad or a group that contains it.
   This is the same test as ai_index_has_squad, inline in its caller. */
__forceinline bool ai_observer_selection_has_squad(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad:
		result = squad_index == (ai_index & k_ai_index_value_mask);
		break;
	case _ai_index_type_squad_group:
		result = squad_is_in_group(squad_index, ai_index & k_ai_index_value_mask);
		break;
	case _ai_index_type_actor:
		result = false;
		break;
	case _ai_index_type_starting_location:
		result = false;
		break;
	}
	return result;
}

// Give selected observers a five-second detection cue for targets they already reference.
// Ignored targets and suppressed perception bypass the cue. Mounted weapons in vehicles
// use the driver's detection, or none without a matching reference.
// @retail 0x273ac0
void __stdcall ai_reveal_target_actors(long ai_index, long target_ai_index)
{
	dword clump_bits[k_clump_mask_words];
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	// Actors in one clump share a list of targets. Visit it only once.
	clump_bits[0] = 0;
	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long actor_clump_index = actor->clump_index;
		if (actor_clump_index == NONE)
			continue;
		long clump_index = actor_clump_index;
		if (bit_vector_test(clump_bits, clump_index & k_record_pool_index_mask))
			continue;
		bit_vector_set(clump_bits, clump_index & k_record_pool_index_mask, true);

		// Match the target by squad membership or by its own actor index.
		long prop_index = ((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].first_prop;
		while (prop_index != NONE)
		{
			s_ai_prop *prop = &((s_ai_prop *)g_props->data)[prop_index & k_record_pool_index_mask];
			long target_actor_index = prop->actor_index;
			if (target_actor_index != NONE)
			{
				bool target_matches = false;
				switch (ai_index_get_type(target_ai_index))
				{
				case _ai_index_type_squad:
				case _ai_index_type_squad_group:
				{
					s_actor_datum *target_datum = actor_datum_get(target_actor_index);
					if (target_datum->squad_index != NONE)
						target_matches = ai_index_has_squad(target_ai_index, target_datum->squad_index);
					break;
				}
				case _ai_index_type_actor:
				case _ai_index_type_starting_location:
					target_matches = target_actor_index == ai_index_resolve_actor(target_ai_index);
					break;
				}

				// Each reference belongs to one observer. Check that observer separately.
				if (target_matches)
				{
					long reference_index = prop->first_ref_index;
					while (reference_index != NONE)
					{
						s_prop_ref *reference = &((s_prop_ref *)g_prop_references->data)[
							reference_index & k_record_pool_index_mask];
						long observer_index = reference->actor_index;
						bool observer_matches = false;
						switch (ai_index_get_type(ai_index))
						{
						case _ai_index_type_squad:
						case _ai_index_type_squad_group:
						{
							s_actor_datum *observer = actor_datum_get(observer_index);
							if (observer->squad_index != NONE)
							{
								observer_matches = ai_observer_selection_has_squad(ai_index, observer->squad_index);
							}
							break;
						}
						case _ai_index_type_actor:
						case _ai_index_type_starting_location:
							observer_matches = observer_index == ai_index_resolve_actor(ai_index);
							break;
						}

						// Repeat the lookup for the write as the original compiler does.
						if (observer_matches)
						{
							s_prop_ref *update = &((s_prop_ref *)g_prop_references->data)[
								reference_index & k_record_pool_index_mask];
							update->recent_event_type = _prop_event_scripted;
							update->event_remaining_ticks = (short)ai_seconds_to_ticks_round(k_script_reveal_seconds);
						}
						reference_index = reference->next_for_prop;
					}
				}
			}
			prop_index = prop->next_index;
		}
	}
}

// Remove selected actors and their swarms or request deletion of their units.
// Also remove squad vehicles. Only this second pass spares vehicles tied to a player.
// @retail 0x2736c0
void __stdcall ai_erase_selection(long ai_index)
{
	if (ai_index != NONE)
	{
		s_ai_squad_iterator squad_cursor;
		s_ai_actor_iterator actor_cursor;
		s_actor_datum *actor;

		// The actor being updated must survive until the next deletion pass.
		// The behavior view supplies the pending_deletion flag.
		ai_actor_iterator_new(ai_index, &actor_cursor);
		while ((actor = ai_actor_iterator_next(&actor_cursor)) != NULL)
		{
			if (actor_cursor.actor_index == g_ai_current_actor_index)
				((s_actor_view *)actor)->pending_deletion = true;
			else
			{
				s_actor_datum *erased_actor = actor_datum_get(actor_cursor.actor_index);
				long erased_unit_index = erased_actor->unit_index;
				long erased_swarm_index = erased_actor->swarm_index;
				actor_remove_and_adjust_drops(actor_cursor.actor_index);
				if (erased_unit_index != NONE)
					object_request_deletion(erased_unit_index);
				else if (erased_swarm_index != NONE)
					swarm_delete(erased_swarm_index);
			}
		}

		// Rebuild each squad's list in reverse order from vehicles tied to a player until a lookup fails.
		s_squad_datum *squad;
		ai_squad_iterator_new_inline(&squad_cursor, ai_index);
		while ((squad = ai_squad_iterator_next(&squad_cursor)) != NULL)
		{
			long next_vehicle_index = squad->first_vehicle_index;
			long kept_vehicle_index = NONE;
			while (next_vehicle_index != NONE)
			{
				long vehicle_index = next_vehicle_index;
				s_vehicle_record *vehicle = (s_vehicle_record *)object_try_get(next_vehicle_index, k_object_vehicle_flag);
				if (!vehicle)
					break;
				next_vehicle_index = vehicle->next_squad_vehicle_index;
				if (!object_is_tied_to_player(vehicle_index))
				{
					vehicle->squad_index = NONE;
					object_request_deletion(vehicle_index);
				}
				else
				{
					vehicle->next_squad_vehicle_index = kept_vehicle_index;
					kept_vehicle_index = vehicle_index;
				}
			}
			squad->first_vehicle_index = kept_vehicle_index;
		}
	}
}

/* Return true if a child unit has this seat index or a vehicle blocks or reserves the seat.
   With no steering seat, the driver index is NONE and can match an unseated child. */
PRIVATE __forceinline bool vehicle_seat_is_unavailable(long unit_index, short seat_index, s_slot_object_view *object)
{
	bool result = false;
	if (unit_seat_find_seated_child(unit_index, seat_index) != NONE)
		result = true;
	else if (object->type == _object_kind_vehicle &&
		((object->blocked_seats & (1 << seat_index)) || (object->reserved_seats & (1 << seat_index))))
		result = true;
	return result;
}

// Follow model variant attachments to the controlling vehicle, or return the original object
// if the controller is not a vehicle. The chain must end at a live object.
PRIVATE __forceinline long vehicle_resolve_controlling_parent(long object_index)
{
	long result = object_index;
	long controller_index = object_index;
	while (controller_index != NONE)
	{
		// The slot view omits the flag for a child attached by the model variant.
		s_object const *object = (s_object const *)object_get(controller_index);
		if (!TEST_FIELD_BIT(object->is_variant_child))
			break;
		controller_index = object->parent_index;
	}
	if (object_header_get(controller_index)->type == _object_kind_vehicle)
		result = controller_index;
	return result;
}

// Offers seats in the selected squads' vehicles and returns the number of entry behaviors started.
// Each round offers the best remaining seat once, to the nearest candidate. The actor
// can fail to start the behavior or start it and defer choosing a seat.
// @retail 0x274470
short __stdcall ai_board_squad_vehicles(long ai_index)
{
	struct
	{
		s_vehicle_enter_slot enter_slot;
		s_ai_actor_iterator boarding_iterator;
	} walk;
	dword unavailable_seats[k_squad_seat_capacity / k_bit_vector_dword_bits];
	s_object_seat seats[k_squad_seat_capacity];
	short seat_count = 0;
	short entry_behaviors_started = 0;
	short actors_without_entry_behavior = 0;

	// Collection stops at 320 seats, including those on units attached by model variants.
	// Dead units contribute no seats of their own, but their attached units can.
	memset(unavailable_seats, 0, sizeof(unavailable_seats));
	{
		s_ai_squad_iterator squad_walk_state;
		ai_squad_iterator_new_inline(&squad_walk_state, ai_index);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&squad_walk_state)) != NULL)
		{
			long squad_vehicle_index = squad->first_vehicle_index;
			while (squad_vehicle_index != NONE && seat_count < k_squad_seat_capacity)
			{
				s_vehicle_record *vehicle = (s_vehicle_record *)ai_script_object_get(squad_vehicle_index);
				short vehicle_seat_count = 0;
				unit_collect_seats(squad_vehicle_index, &seats[seat_count], &vehicle_seat_count,
					k_squad_seat_capacity - seat_count);
				seat_count += vehicle_seat_count;
				squad_vehicle_index = vehicle->next_squad_vehicle_index;
			}
			if (seat_count >= k_squad_seat_capacity)
				break;
		}
	}

	// Exclude occupied, blocked and reserved seats before making assignments.
	for (short i = 0; i < seat_count; i++)
		if (vehicle_seat_is_unavailable(seats[i].object_index, seats[i].seat_index, object_get(seats[i].object_index)))
			bit_vector_set(unavailable_seats, i, true);

	// An unarmed driver seat scores only if some actor lacks an entry behavior. Riders count too.
	ai_actor_iterator_new(ai_index, &walk.boarding_iterator);
	while (ai_actor_iterator_next(&walk.boarding_iterator))
		if (actor_behavior_find_level(walk.boarding_iterator.actor_index, _behavior_vehicle_enter) == NONE)
			actors_without_entry_behavior++;

	for (;;)
	{
		// Armed steering seats count as driver seats. Seats without steering score only
		// if the controlling object's first steering seat is unavailable. With no such seat,
		// an unseated child can satisfy that test. Adjacent seats on one object share the check.
		short best_seat_index = NONE;
		real best_score = 0.0f;
		long scored_object_index = NONE;
		bool driver_seat_unavailable = false;
		for (short candidate_index = 0; candidate_index < seat_count; candidate_index++)
		{
			s_object_seat *candidate = &seats[candidate_index];
			if (candidate->object_index != scored_object_index)
			{
				scored_object_index = candidate->object_index;
				long controlling_index = vehicle_resolve_controlling_parent(scored_object_index);
				driver_seat_unavailable = vehicle_seat_is_unavailable(controlling_index,
					vehicle_driver_seat_index(controlling_index), object_get(controlling_index));
			}
			if (!bit_vector_test(unavailable_seats, candidate_index))
			{
				s_unit_seat_definition *seat_definition = candidate->definition;
				real score = 0.0f;
				if (TEST_FIELD_BIT(seat_definition->flags.can_steer))
				{
					if (TEST_FIELD_BIT(seat_definition->flags.controls_weapon))
						score = k_squad_armed_driver_score;
					else if (actors_without_entry_behavior > 0)
						score = k_squad_driver_score;
				}
				else if (TEST_FIELD_BIT(seat_definition->flags.controls_weapon))
				{
					score = driver_seat_unavailable ? k_squad_gunner_score : 0.0f;
				}
				else if (!TEST_FIELD_BIT(seat_definition->flags.is_boarding_seat))
				{
					score = driver_seat_unavailable ? k_squad_passenger_score : 0.0f;
				}
				if (score > best_score)
				{
					best_score = score;
					best_seat_index = candidate_index;
				}
			}
		}
		if (best_seat_index == NONE)
			break;

		// Distance is to the seat's owner, which can be a child unit. Only actors
		// without a recorded vehicle or a vehicle entry behavior compete.
		long target_object_index = seats[best_seat_index].object_index;
		short target_seat_index = seats[best_seat_index].seat_index;
		real nearest_distance_squared = k_real_max;
		long nearest_actor_index = NONE;
		if (best_score == 0.0f)
			break;
		point3f target_object_position;
		object_get_world_position(target_object_index, &target_object_position);
		s_ai_actor_iterator actor_walk_state;
		ai_actor_iterator_new(ai_index, &actor_walk_state);
		s_actor_datum *actor;
		while ((actor = ai_actor_iterator_next(&actor_walk_state)) != NULL)
		{
			if (actor_behavior_find_level(actor_walk_state.actor_index, _behavior_vehicle_enter) == NONE &&
				actor->vehicle_index == NONE)
			{
				vector3f offset;
				vector3d_from_points3d(&actor->position, &target_object_position, &offset);
				real distance_squared = length_sq3f(&offset);
				if (distance_squared < nearest_distance_squared)
				{
					nearest_actor_index = actor_walk_state.actor_index;
					nearest_distance_squared = distance_squared;
				}
			}
		}

		// Try this seat once, even if the actor cannot start the entry behavior.
		if (nearest_actor_index != NONE)
		{
			memset(&walk.enter_slot, 0, sizeof(walk.enter_slot));
			walk.enter_slot.seat_index = target_seat_index;
			walk.enter_slot.near_radius = k_real_max;
			walk.enter_slot.far_radius = k_real_max;
			walk.enter_slot.object_index = target_object_index;
			walk.enter_slot.requires_reach_check = false;
			walk.enter_slot.can_change_seats = false;
			walk.enter_slot.has_vehicle_target = true;
			walk.enter_slot.is_scripted = true;
			if (actor_behavior_start_at_level(nearest_actor_index, _behavior_vehicle_enter,
				(s_slot *)&walk.enter_slot, k_vehicle_entry_level))
			{
				entry_behaviors_started++;
				actors_without_entry_behavior--;
			}
		}
		bit_vector_set(unavailable_seats, best_seat_index, true);
	}
	return entry_behaviors_started;
}
