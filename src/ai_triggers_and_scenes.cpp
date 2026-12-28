// @flags /O2 /arch:SSE /Gr
/* Squads and scripts use scenario triggers to test conditions on a squad or squad group.
   A scene assigns actors to roles and starts a joint command script that the participants share.
   Start at ai_order_choose_transition for changes of orders and ai_scene_try_start for scenes. */

#include "ai_triggers_and_scenes.h"
#include "character_tag_accessors.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "unit_dialogue_state.h"
#include "hs_scheduler.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_script_commands.h"
#include "bit_vector.h"
#include <string.h>
#include "command_scripts.h"
#include "hs_script_execution.h"
#include "vocalization_selection.h"
#include "trigger_volumes.h"
#include "squad_management.h"
#include "checkpoint_sequence.h"
#include "game_time_conversion.h"

enum
{
	k_trigger_name_length = 0x20,
	k_latch_trigger_flag = 1,
	k_invert_condition_flag = 1,
	k_scene_repeatable_flag = 1,
	k_squad_saw_player_flag = 8,
	k_scene_role_limit = 10,
	k_scene_assignment_limit = 12,
	_combine_any = 0,
	_scene_first_ai = 0,
	_scene_second_ai = 1,
	_scene_third_ai = 2
};

enum e_ai_trigger_condition
{
	_condition_minimum_units = 0,
	_condition_maximum_units = 1,
	_condition_minimum_vitality = 2,
	_condition_maximum_vitality = 3,
	_condition_in_combat = 4,
	_condition_order_age = 5,
	_condition_never = 6,
	_condition_script_true = 7,
	_condition_script_false = 8,
	_condition_any_player_inside = 9,
	_condition_all_players_inside = 10,
	_condition_minimum_alertness = 11,
	_condition_maximum_alertness = 12,
	_condition_in_position = 13,
	_condition_fully_mounted = 14,
	_condition_saw_player = 15,
	_condition_minimum_combatants = 16,
	_condition_maximum_combatants = 17,
	_condition_player_in_range = 18,
	_condition_player_fire_quiet = 19,
	_condition_can_save = 20,
};

struct s_ai_trigger_condition_parameters
{
	short condition_type;
	short squad_index;
	short squad_group_index;
	short count_or_tick_limit; // Unit count, combatant count, alertness level or order age in ticks.
	real value_threshold; // Average vitality, distance to a player or seconds since the last player shot.
	short trigger_volume_index;
	byte unknown0e[0x22];
	short script_index;
	short unknown32;
	byte flags;
	byte unknown35[3];
};
CHECK_SIZE(s_ai_trigger_condition_parameters, 0x38);
CHECK_OFFSET(s_ai_trigger_condition_parameters, script_index, 0x30);
CHECK_OFFSET(s_ai_trigger_condition_parameters, flags, 0x34);

// The trigger condition array is byte-aligned to match the original's code.
// The two condition evaluators read it through a typed pointer.
struct s_ai_trigger_condition
{
	byte parameters[sizeof(s_ai_trigger_condition_parameters)];
};

struct s_ai_trigger
{
	char name[k_trigger_name_length];
	byte flags;
	byte unknown21[3];
	short combine_mode;
	byte unknown26[2];
	long condition_count;
	s_ai_trigger_condition *conditions;
};

CHECK_SIZE(s_ai_trigger, 0x30);

extern void *g_ai_trigger_latched_flags;

// Starts the script of an order, if it has one, for the squad or squad group of the ai index.
// @retail 0x291740
void ai_order_start_script(short order_index, long ai_index)
{
	s_loaded_scenario *scenario = g_scenario;
	s_scenario_order *order = &scenario->orders[order_index];
	switch (order->script_index)
	{
	case NONE:
		break;
	default:
		g_ai_script_context_squad = ai_index;
		hs_start_expression_thread(scenario->scripts[order->script_index].root_node_index, false);
		break;
	}
}

bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *condition, long tested_group_index, bool *missing_trigger_volume_out);
bool ai_squad_condition_is_met(s_ai_trigger_condition *condition, long tested_squad_index, bool *missing_trigger_volume_out);

// One cast for a scene: an actor for each role, its score and the voice (dialogue) it takes for the role.
// A role without a dialogue list has zero in dialogue_names. A model variant index of NONE keeps the actor's voice.
// During the search only the roles before the current one count toward the cast.
struct s_ai_scene_assignment
{
	long actor_indices[k_scene_role_limit];
	real scores[k_scene_role_limit];
	long dialogue_names[k_scene_role_limit];
	short model_variant_indices[k_scene_role_limit];
};
CHECK_SIZE(s_ai_scene_assignment, 0x8c);

// Scores an actor for a scene role using its best speaker weight across players.
// The weight is zero beyond eight world units from every player and one with no player units.
// It favors speakers close to and in front of a player. Tracking a player without seeing them
// reduces the bonus.
// A dialogue is a voice, and a role can list the dialogues it accepts.
// Keeping the current dialogue adds one point. A role without a dialogue list earns that bonus too.
// An actor already cast, without a unit or unable to supply a required unused dialogue scores zero.
// Only a dialogue change sets model_variant_index to a value other than NONE.
// @retail 0x291800
real ai_scene_score_candidate(long actor_index, s_ai_scene_role const *role,
	s_ai_scene_assignment const *partial_cast, short filled_role_count, long *dialogue_name, short *model_variant_index)
{
	real score = 0.0f;
	s_actor_view *actor;
	bool keeps_dialogue;
	*dialogue_name = 0;
	*model_variant_index = NONE;

	// An actor cannot play two roles in the same scene.
	for (short filled_role_index = 0; filled_role_index < filled_role_count; filled_role_index++)
	{
		if (partial_cast->actor_indices[filled_role_index] == actor_index)
			goto done;
	}
	actor = actor_get(actor_index);
	if (actor->unit_index == NONE)
		goto done;

	// A role without a dialogue list accepts the actor as it is.
	long role_dialogue_count = role->dialogue_name_count;
	if (role_dialogue_count > 0)
	{
		s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
		// Each unit stores its dialogue at a variable offset within its record.
		s_unit_dialogue_state *dialogue = (s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset);
		if (dialogue->tag_index == NONE)
			goto done;
		for (short filled_role_index = 0; filled_role_index < filled_role_count; filled_role_index++)
		{
			if (partial_cast->dialogue_names[filled_role_index] == dialogue->definition_name)
				goto choose_alternative;
		}
		for (short role_dialogue_index = 0; role_dialogue_index < role_dialogue_count; role_dialogue_index++)
		{
			if (role->dialogue_names[role_dialogue_index] == dialogue->definition_name)
			{
				*dialogue_name = dialogue->definition_name;
				goto keep_current;
			}
		}
choose_alternative:
		// Take the first unused name in role order that this character can supply.
		{
			s_character_definition *character = (s_character_definition *)g_tag_instances[
				actor->character_index & k_tag_index_mask].bytes;
			long character_variant_count = character->variant_count;
			if (character_variant_count <= 0)
				goto done;
			for (short option_index = 0; option_index < role_dialogue_count; option_index++)
			{
				long const *wanted_name = &role->dialogue_names[option_index];
				for (short filled_role_index = 0; filled_role_index < filled_role_count; filled_role_index++)
				{
					if (partial_cast->dialogue_names[filled_role_index] == *wanted_name)
						goto next_option;
				}
				for (short character_variant_index = 0; character_variant_index < character_variant_count; character_variant_index++)
				{
					s_actor_variant_entry const *character_variant = &character->variants[character_variant_index];
					if (character_variant->dialogue_name == *wanted_name)
					{
						*dialogue_name = character_variant->dialogue_name;
						*model_variant_index = character_variant->model_variant_index;
						keeps_dialogue = false;
						goto score_actor;
					}
				}
next_option:
				;
			}
			goto done;
		}
	}
keep_current:
	keeps_dialogue = true;
score_actor:
	score = vocalization_get_player_weight(actor->unit_index);
	if (keeps_dialogue)
		score += 1.0f;
done:
	return score;
}

// Tests whether the triggers for a change of orders hold for a squad or squad group.
// An inverted reference counts when its trigger is false. All modes except "any" require every entry.
// @retail 0x290d90
bool ai_order_transition_is_triggered(s_ai_order_transition *transition, long squad_index, long squad_group_index)
{
	short matched = 0;
	short needed;
	if (transition->combine_mode == _combine_any)
		needed = 1;
	else
		needed = (short)transition->count;
	for (short trigger_index = 0; trigger_index < transition->count; trigger_index++)
	{
		s_ai_order_trigger_reference *entry = &transition->entries[trigger_index];
		if (entry->trigger_index != NONE &&
			ai_trigger_is_true(entry->trigger_index, squad_index, squad_group_index) != (bool)entry->inverted)
		{
			matched++;
			if (matched >= needed)
				break;
		}
	}
	return matched >= needed;
}

// Returns the next order and supplies the delay and dialogue from the last transition whose triggers hold.
// Returns NONE and leaves both outputs untouched if no transition qualifies.
// @retail 0x290cd0
short ai_order_choose_transition(short order_index, long squad_index, long squad_group_index, short *delay_ticks_out, short *dialogue_type_out)
{
	s_scenario_order *definition = &g_scenario->orders[order_index];
	long next_order_index = NONE;
	for (short transition_index = 0; transition_index < definition->transition_count; transition_index++)
	{
		s_ai_order_transition *transition = &definition->transitions[transition_index];
		if (ai_order_transition_is_triggered(transition, squad_index, squad_group_index))
		{
			next_order_index = transition->next_order_index;
			if (dialogue_type_out)
			{
				short dialogue = transition->dialogue;
				*dialogue_type_out = dialogue == k_no_order_dialogue ? (short)NONE : (short)(dialogue + k_order_dialogue_base);
			}
			if (delay_ticks_out)
			{
				*delay_ticks_out = (short)real_to_long(g_game_time_globals->ticks_per_second * transition->delay_seconds);
			}
		}
	}
	return (short)next_order_index;
}

// Finds a trigger by its name, in upper or lower case. Returns -1 if there is none.
// @retail 0x291790
short ai_trigger_find_by_name(char const *name)
{
	short result = NONE;
	s_loaded_scenario *scenario = g_scenario;

	if (scenario)
	{
		short trigger_index;
		for (trigger_index = 0; trigger_index < scenario->ai_trigger_count; trigger_index++)
		{
			// Each trigger lookup rereads g_scenario to match the original's code.
			s_ai_trigger *trigger = &g_scenario->ai_triggers[trigger_index];
			if (!_strnicmp(trigger->name, name, sizeof(trigger->name)))
			{
				result = trigger_index;
				break;
			}
		}
	}
	return result;
}

// Tests whether a trigger holds for a squad or squad group, combining any or all of its conditions.
// A latched trigger stays true for every squad and group once any of them satisfies it.
// @retail 0x290e20
bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index)
{
	bool triggered = false;
	s_ai_trigger *trigger = &g_scenario->ai_triggers[trigger_index];

	if ((trigger->flags & k_latch_trigger_flag) && bit_vector_test((dword const *)g_ai_trigger_latched_flags, trigger_index))
		triggered = true;
	if (!triggered)
	{
		short matched = 0;
		short needed;
		short condition_index;
		bool missing_trigger_volume = false;

		if (trigger->combine_mode == _combine_any)
			needed = 1;
		else
			needed = (short)trigger->condition_count;

		for (condition_index = 0; condition_index < trigger->condition_count; condition_index++)
		{
			s_ai_trigger_condition *condition = &trigger->conditions[condition_index];

			if ((squad_group_index != NONE &&
					ai_group_condition_is_met(condition, squad_group_index, &missing_trigger_volume)) ||
				(squad_index != NONE &&
					ai_squad_condition_is_met(condition, squad_index, &missing_trigger_volume)) ||
				(squad_index == NONE && squad_group_index == NONE &&
					ai_squad_condition_is_met(condition, NONE, &missing_trigger_volume)))
			{
				matched++;
				if (matched >= needed)
					break;
			}
		}

		if (matched >= needed)
		{
			triggered = true;
			if (trigger->flags & k_latch_trigger_flag)
				bit_vector_set((dword *)g_ai_trigger_latched_flags, trigger_index, true);
		}
	}
	return triggered;
}

struct s_ai_scene_trigger
{
	short combine_mode;
	byte unknown02[2];
	long condition_count;
	s_ai_order_trigger_reference *conditions;
};

// Finds complete casts for a scene by filling the remaining roles recursively.
// Each role names the AI argument that supplies its actors. The search stops when the assignment array is full.
// @retail 0x2919e0
void __stdcall ai_scene_enumerate_assignments(s_ai_scene *scene, s_ai_scene_assignment *assignments, short *assignment_count, short maximum_count,
	short role_index, short role_count, long first_ai_index, long second_ai_index, long third_ai_index)
{
	s_ai_scene_assignment *assignment = &assignments[*assignment_count];
	s_ai_scene_role *role = &scene->roles[role_index];
	bool is_last_role = role_index + 1 >= role_count;
	long role_ai_index;
	switch (role->ai_argument_index)
	{
	case _scene_first_ai:
		role_ai_index = first_ai_index;
		break;
	case _scene_second_ai:
		role_ai_index = second_ai_index;
		break;
	case _scene_third_ai:
		role_ai_index = third_ai_index;
		break;
	default:
		return;
	}
	if (role_ai_index == NONE)
		return;
	s_ai_actor_iterator actor_iterator;
	s_ai_actor_iterator *iterator = &actor_iterator;
	// Keep the reference so the original compiler leaves the iterator pointer on the stack.
	s_ai_actor_iterator *const &iterator_reference = iterator;
	ai_actor_iterator_new(role_ai_index, iterator_reference);
	while (ai_actor_iterator_next(&actor_iterator))
	{
		if (*assignment_count >= maximum_count)
			break;
		long dialogue_name;
		short model_variant_index;
		real score = ai_scene_score_candidate(actor_iterator.actor_index, role, assignment,
			role_index, &dialogue_name, &model_variant_index);
		if (score > 0.0f)
		{
			assignment->actor_indices[role_index] = actor_iterator.actor_index;
			assignment->dialogue_names[role_index] = dialogue_name;
			assignment->scores[role_index] = score;
			assignment->model_variant_indices[role_index] = model_variant_index;
			if (is_last_role)
			{
				++*assignment_count;
				if (*assignment_count >= maximum_count)
					break;
				// Carry the earlier roles into the next candidate cast.
				assignment = &assignments[*assignment_count];
				*assignment = assignments[*assignment_count - 1];
			}
			else
			{
				ai_scene_enumerate_assignments(scene, assignments, assignment_count, maximum_count, role_index + 1, role_count,
					first_ai_index, second_ai_index, third_ai_index);
				assignment = &assignments[*assignment_count];
			}
		}
	}
}

extern void *g_ai_scene_started_flags;

// Returns true if the named scene's joint script starts with the highest scoring cast found before the search limit.
// Checks only the first entry of scene->triggers. The entry lists scenario triggers and says whether any or all
// must hold. Without an entry, or with an empty list, the scene needs no trigger.
// Rejects previously started scenes unless they are repeatable.
// @retail 0x291b40
bool ai_scene_try_start(long name, short command_script_index, long first_ai_index, long second_ai_index, long third_ai_index)
{
	bool result = false;
	s_loaded_scenario *scenario = g_scenario;
	short scene_index;

	for (scene_index = 0; scene_index < scenario->ai_scene_count; scene_index++)
	{
		s_ai_scene *scene = &scenario->ai_scenes[scene_index];
		if (scene->name == name)
		{
			s_ai_scene_assignment assignments[k_scene_assignment_limit];
			short assignment_count = 0;

			// A repeatable scene ignores the record of earlier starts.
			if (!(scene->flags & k_scene_repeatable_flag) &&
				(((dword *)g_ai_scene_started_flags)[scene_index >> k_bit_vector_dword_shift] & (1 << (scene_index & k_bit_vector_dword_mask))))
				goto done;

			if (scene->trigger_count > 0 && scene->triggers->condition_count > 0)
			{
				s_ai_scene_trigger *trigger = scene->triggers;
				short squad_index = NONE;
				short squad_group_index = NONE;
				bool requires_any = trigger->combine_mode == _combine_any;
				bool requires_all;
				short condition_index;

				// Use the first argument's squad or group for the scene conditions.
				// The switch extracts the AI index type inline to match the original's code.
				// Keep the pool lookups here and in the condition tests written out for the
				// original compiler. The low 16 bits of each handle select the record.
				switch ((dword)first_ai_index >> k_ai_index_type_shift)
				{
				case _ai_index_type_squad:
					squad_index = (short)first_ai_index;
					break;
				case _ai_index_type_squad_group:
					squad_group_index = (short)first_ai_index;
					break;
				case _ai_index_type_actor:
				case _ai_index_type_starting_location:
				{
					long actor_index = ai_index_resolve_actor(first_ai_index);
					if (actor_index != NONE)
						squad_index = ((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].squad_index_low;
					break;
				}
				}


				// "Any" exits on the first success. Other modes exit on the first failure.
				requires_all = !requires_any;
				for (condition_index = 0; condition_index < trigger->condition_count; condition_index++)
				{
					s_ai_order_trigger_reference *condition = &trigger->conditions[condition_index];
					bool holds = ai_trigger_is_true(condition->unsigned_trigger_index, squad_index, squad_group_index);
					if (condition->flags & k_invert_condition_flag)
						holds = !holds;
					if (holds)
					{
						if (requires_any)
							goto assign;
					}
					else if (!requires_any)
					{
						goto done;
					}
				}
				if (!requires_all)
					goto done;
			}

		assign:
			// Score complete casts in the order found. The first wins a tie.
			ai_scene_enumerate_assignments(scene, assignments, &assignment_count, k_scene_assignment_limit, 0,
				(short)scene->role_count, first_ai_index, second_ai_index, third_ai_index);
			if (assignment_count > 0)
			{
				real best_score = 0.0f;
				short best_index = NONE;
				short cast_index;

				for (cast_index = 0; cast_index < assignment_count; cast_index++)
				{
					real score = 0.0f;
					short role_index;
					for (role_index = 0; role_index < scene->role_count; role_index++)
						score += assignments[cast_index].scores[role_index];
					if (score > best_score)
					{
						best_score = score;
						best_index = cast_index;
					}
				}

				if (best_index != NONE)
				{
					// New dialogue definitions persist even if the script fails to start.
					s_ai_scene_assignment *assignment = &assignments[best_index];
					short role_index;

					for (role_index = 0; role_index < scene->role_count; role_index++)
					{
						s_actor_view *actor = &((s_actor_view *)g_actors->data)[
							assignment->actor_indices[role_index] & k_record_pool_index_mask];
						s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
						short model_variant_index = assignment->model_variant_indices[role_index];
						long dialogue_name = assignment->dialogue_names[role_index];
						if (((s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset))->definition_name != dialogue_name &&
							dialogue_name && model_variant_index != NONE)
						{
							s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[
								((s_object_definition *)g_tag_instances[
									unit->definition_index & k_tag_index_mask].bytes)->model_tag_index & k_tag_index_mask].bytes;
							if (model_variant_index >= 0 && model_variant_index < model->variant_count)
							{
								// The unit is fetched again for the dialogue writes
								// to match the original's code.
								s_unit_record *written_unit = (s_unit_record *)object_get(actor->unit_index);
								s_unit_dialogue_state *dialogue = (s_unit_dialogue_state *)((byte *)written_unit + written_unit->dialogue_offset);
								dialogue->tag_index = model->variants[model_variant_index].dialogue_tag_index;
								dialogue->definition_name = dialogue_name;
							}
						}
					}

					// The script uses each role's index as its participant index.
					// If the script cannot go first in an actor's queue, that actor's entry becomes NONE.
					// The shared script can start even if no actor gets it.
					bool started = joint_command_script_start(scene_index, command_script_index,
						assignment->actor_indices, (short)scene->role_count);
					result = started;
					if (started)
						((dword *)g_ai_scene_started_flags)[scene_index >> k_bit_vector_dword_shift] |= 1 << (scene_index & k_bit_vector_dword_mask);
				}
			}
			goto done;
		}
	}

	done:
	return result;
}

/* Returns true only in the any-player test when at least one player's unit is inside the volume.
   The all-players test always fails. Its result starts as false and each step combines it
   with the next result using "and". */
// @retail 0x291670
bool ai_trigger_has_players_inside(short trigger_volume_index, bool all_players)
{
	bool result = false;
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_player_datum *player;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		bool inside = false;
		// Test the center of the unit bounds, which can differ from its origin.
		if (player->unit_index != NONE)
		{
			if (trigger_volume_contains_point(trigger_volume_index,
				&((s_object_header_datum *)g_object_headers->data)[
					player->unit_index & k_record_pool_index_mask].object->bounds_center))
				inside = true;
		}
		if (all_players)
			result &= inside;
		else if (inside)
		{
			result = inside;
			goto done;
		}
	}
done:
	return result;
}

// Returns true if the squad meets the condition after any inversion.
// A squad or group named by the condition takes precedence.
// Until the squad's orders are initialized, member tests and _condition_never return false even if the
// condition is inverted.
// A missing trigger volume sets *missing_trigger_volume_out to true. Other tests leave it unchanged.
// @retail 0x290f60
bool ai_squad_condition_is_met(s_ai_trigger_condition *condition, long tested_squad_index, bool *missing_trigger_volume_out)
{
	s_ai_trigger_condition_parameters *parameters = (s_ai_trigger_condition_parameters *)condition;
	bool is_met = false;
	if (parameters->squad_index != NONE)
		tested_squad_index = parameters->squad_index;
	else if (parameters->squad_group_index != NONE)
		return ai_group_condition_is_met(condition, NONE, missing_trigger_volume_out);
	s_squad_datum *squad = tested_squad_index != NONE ?
		(s_squad_datum *)(g_squads->data +
			(tested_squad_index & k_record_pool_index_mask) * (long)sizeof(s_squad_datum)) : NULL;

	// Until the squad's orders are initialized, return false and skip the inversion.
	switch (parameters->condition_type)
	{
	case _condition_minimum_units:
	case _condition_maximum_units:
	case _condition_minimum_vitality:
	case _condition_maximum_vitality:
	case _condition_in_combat:
	case _condition_never:
	case _condition_minimum_alertness:
	case _condition_maximum_alertness:
	case _condition_in_position:
	case _condition_fully_mounted:
	case _condition_saw_player:
	case _condition_minimum_combatants:
	case _condition_maximum_combatants:
	case _condition_player_in_range:
		if (!squad || !(squad->signed_flags & k_squad_orders_initialized_flag))
			goto done;
		break;
	}

	// Compare the latest member totals, or the age of the current order.
	switch (parameters->condition_type)
	{
	case _condition_minimum_units:
		if (squad && squad->unit_count >= parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_maximum_units:
		if (squad && squad->unit_count <= parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_minimum_vitality:
		if (squad && squad->average_vitality >= parameters->value_threshold)
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_maximum_vitality:
		if (squad && squad->average_vitality <= parameters->value_threshold)
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_in_combat:
		if (squad && (squad->signed_flags & k_squad_in_combat_flag))
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_order_age:
		if (squad && g_game_time_globals->game_time > squad->order_start_time + parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case _condition_never:
		break;

	// Run the condition script with this AI reference as its context.
	case _condition_script_true:
		if (squad && parameters->script_index != NONE)
		{
			s_hs_script *script = &g_scenario->scripts[parameters->script_index];
			g_ai_script_context_squad = tested_squad_index & k_ai_index_value_mask;
			script_value script_result;
			script_result.long_integer = hs_evaluate_expression_immediately(script->root_node_index);
			is_met = script_result.boolean;
		}
		else
			is_met = false;
		break;
	case _condition_script_false:
		if (squad && parameters->script_index != NONE)
		{
			s_hs_script *script = &g_scenario->scripts[parameters->script_index];
			g_ai_script_context_squad = tested_squad_index & k_ai_index_value_mask;
			script_value script_result;
			script_result.long_integer = hs_evaluate_expression_immediately(script->root_node_index);
			is_met = !script_result.boolean;
		}
		else
			is_met = false;
		break;

	// Report a missing volume separately from the result of the test.
	case _condition_any_player_inside:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, false);
		else
			*missing_trigger_volume_out = true;
		break;
	case _condition_all_players_inside:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, true);
		else
			*missing_trigger_volume_out = true;
		break;

	// Use the highest alertness among members tracking a prop.
	// A prop is a record of an object or swarm shared by a clump of actors that track targets together.
	case _condition_minimum_alertness:
		if (squad)
			is_met = squad->maximum_alertness >= parameters->count_or_tick_limit;
		break;
	case _condition_maximum_alertness:
		if (squad)
			is_met = squad->maximum_alertness <= parameters->count_or_tick_limit;
		break;
	case _condition_in_position:
		if (tested_squad_index != NONE)
			is_met = squad_is_in_position(tested_squad_index);
		break;
	case _condition_fully_mounted:
		if (tested_squad_index != NONE)
			is_met = squad_is_fully_mounted(tested_squad_index);
		break;
	case _condition_saw_player:
		if (squad)
			is_met = (squad->signed_flags & k_squad_saw_player_flag) != 0;
		break;
	case _condition_minimum_combatants:
		if (squad)
			is_met = squad->combatant_count >= parameters->count_or_tick_limit;
		break;
	case _condition_maximum_combatants:
		if (squad)
			is_met = squad->combatant_count <= parameters->count_or_tick_limit;
		break;
	case _condition_player_in_range:
		if (squad)
			is_met = ai_has_player_in_range(tested_squad_index & k_ai_index_value_mask, parameters->value_threshold);
		break;

	// No recorded shot counts as a quiet interval of any length.
	case _condition_player_fire_quiet:
	{
		long current_time;
		if (g_ai_shared_state->last_player_shot_time == NONE ||
			(current_time = g_game_time_globals->game_time,
			current_time - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(parameters->value_threshold)))
			is_met = true;
		else
			is_met = false;
		break;
	}
	case _condition_can_save:
		is_met = checkpoint_can_save();
		break;
	default:
		is_met = false;
		break;
	}

	// A missing volume still leaves a false result that the condition can invert.
	if (parameters->flags & k_invert_condition_flag)
		is_met = !is_met;
done:
	return is_met;
}

// This view reads orders_initialized and in_combat as bools to match the original's code.
// Using the byte fields in s_squad_group_datum changes the register allocation in ai_group_condition_is_met.
struct s_ai_trigger_group_state
{
	byte unknown00[0x18];
	long order_start_time;
	byte unknown1c[7];
	bool orders_initialized;
	short unit_count;
	byte unknown26[2];
	bool in_combat;
	byte unknown29[3];
	short combatant_count;
	byte unknown2e[2];
	real average_vitality;
	short maximum_alertness;
	byte unknown36[2];
};
CHECK_SIZE(s_ai_trigger_group_state, sizeof(s_squad_group_datum));
CHECK_OFFSET(s_ai_trigger_group_state, orders_initialized, 0x23);
CHECK_OFFSET(s_ai_trigger_group_state, in_combat, 0x28);
CHECK_OFFSET(s_ai_trigger_group_state, maximum_alertness, 0x34);

// Returns true if the squad group meets the condition after any inversion.
// A squad or group named by the condition takes precedence.
// Until the group's orders are initialized, member tests and _condition_never return false even if the
// condition is inverted.
// Every squad in the subtree must be in position or fully mounted for the respective test.
// One sighting suffices for the saw-player test.
// A missing trigger volume sets *missing_trigger_volume_out to true. Other tests leave it unchanged.
// @retail 0x2912c0
bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *condition, long tested_group_index, bool *missing_trigger_volume_out)
{
	bool is_met = false;

	// The parameters are read through references to match the original's code.
	s_ai_trigger_condition *const *condition_reference = &condition;
	long const *group_index_reference = &tested_group_index;
	bool *const *missing_volume_reference = &missing_trigger_volume_out;
	s_ai_trigger_condition_parameters *parameters = (s_ai_trigger_condition_parameters *)*condition_reference;
	if (parameters->squad_index != NONE)
		return ai_squad_condition_is_met(*condition_reference, NONE, *missing_volume_reference);
	long group_index = parameters->squad_group_index != NONE ? parameters->squad_group_index : *group_index_reference;
	s_ai_trigger_group_state *group = (s_ai_trigger_group_state *)squad_group_get(group_index);

	// Until the group's orders are initialized, return false and skip the inversion.
	switch (parameters->condition_type)
	{
	case _condition_minimum_units:
	case _condition_maximum_units:
	case _condition_minimum_vitality:
	case _condition_maximum_vitality:
	case _condition_in_combat:
	case _condition_never:
	case _condition_minimum_alertness:
	case _condition_maximum_alertness:
	case _condition_in_position:
	case _condition_fully_mounted:
	case _condition_saw_player:
	case _condition_minimum_combatants:
	case _condition_maximum_combatants:
	case _condition_player_in_range:
		if (!group || !group->orders_initialized)
			goto done;
		break;
	}
	s_squad_group_iterator iterator;

	// Compare the latest member totals, or the age of the current order.
	switch (parameters->condition_type)
	{
	case _condition_minimum_units:
		is_met = group->unit_count >= parameters->count_or_tick_limit;
		break;
	case _condition_maximum_units:
		is_met = group->unit_count <= parameters->count_or_tick_limit;
		break;
	case _condition_minimum_vitality:
		is_met = group->average_vitality >= parameters->value_threshold;
		break;
	case _condition_maximum_vitality:
		is_met = group->average_vitality <= parameters->value_threshold;
		break;
	case _condition_in_combat:
		is_met = group->in_combat;
		break;
	case _condition_order_age:
		is_met = g_game_time_globals->game_time > group->order_start_time + parameters->count_or_tick_limit;
		break;
	case _condition_never:
		break;

	// Run the condition script with this AI reference as its context.
	case _condition_script_true:
		if (parameters->script_index != NONE)
		{
			s_hs_script *script = &g_scenario->scripts[parameters->script_index];
			g_ai_script_context_squad = (group_index & k_ai_index_value_mask) | k_squad_group_reference_flag;
			script_value true_test_result;
			true_test_result.long_integer = hs_evaluate_expression_immediately(script->root_node_index);
			is_met = true_test_result.boolean;
		}
		else
			is_met = false;
		break;
	case _condition_script_false:
		if (parameters->script_index != NONE)
		{
			s_hs_script *script = &g_scenario->scripts[parameters->script_index];
			g_ai_script_context_squad = (group_index & k_ai_index_value_mask) | k_squad_group_reference_flag;
			script_value false_test_result;
			false_test_result.long_integer = hs_evaluate_expression_immediately(script->root_node_index);
			is_met = !false_test_result.boolean;
		}
		else
			is_met = false;
		break;

	// Report a missing volume separately from the result of the test.
	case _condition_any_player_inside:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, false);
		else
			**missing_volume_reference = true;
		break;
	case _condition_all_players_inside:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, true);
		else
			**missing_volume_reference = true;
		break;

	// Use the highest alertness among members tracking a prop.
	case _condition_minimum_alertness:
		if (group)
			is_met = group->maximum_alertness >= parameters->count_or_tick_limit;
		break;
	case _condition_maximum_alertness:
		if (group)
			is_met = group->maximum_alertness <= parameters->count_or_tick_limit;
		break;

	// Walk the subtree only for tests that need individual squads.
	case _condition_in_position:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = true;
			while (is_met && squad_group_advance_subtree_cursor(&iterator))
				is_met &= squad_is_in_position(iterator.squad_index);
		}
		break;
	case _condition_fully_mounted:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = true;
			while (is_met && squad_group_advance_subtree_cursor(&iterator))
				is_met &= squad_is_fully_mounted(iterator.squad_index);
		}
		break;
	case _condition_saw_player:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = false;
			s_squad_datum *squad;
			while ((squad = squad_group_advance_subtree_cursor(&iterator)) != NULL)
				if (squad->flags_low & k_squad_saw_player_flag)
				{
					is_met = true;
					break;
				}
		}
		break;
	case _condition_minimum_combatants:
		if (group)
			is_met = group->combatant_count >= parameters->count_or_tick_limit;
		break;
	case _condition_maximum_combatants:
		if (group)
			is_met = group->combatant_count <= parameters->count_or_tick_limit;
		break;
	case _condition_player_in_range:
		if (group)
			is_met = ai_has_player_in_range((group_index & k_ai_index_value_mask) | k_squad_group_reference_flag,
				parameters->value_threshold);
		break;

	// No recorded shot counts as a quiet interval of any length.
	case _condition_player_fire_quiet:
	{
		long current_time;
		is_met = g_ai_shared_state->last_player_shot_time == NONE ||
			(current_time = g_game_time_globals->game_time,
			current_time - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(parameters->value_threshold));
		break;
	}
	case _condition_can_save:
		is_met = checkpoint_can_save();
		break;
	default:
		is_met = false;
		break;
	}

	// A missing volume still leaves a false result that the condition can invert.
	if (parameters->flags & k_invert_condition_flag)
		is_met = !is_met;
done:
	return is_met;
}
