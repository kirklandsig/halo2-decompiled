// @flags /O2 /arch:SSE /Gr
/* AI_TRIGGERS_AND_SCENES.CPP: the scenario's named ai triggers (0x30 bytes each at
   +0x248 of g_scenario): a lookup by name and the test whether enough of a
   trigger's conditions hold for a squad or squad group (outside functions
   ai script query ai_named_trigger_is_true needs) */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_script_commands.h"
#include "bit_vector.h"
#include <string.h>

/* a condition of a trigger (0x38 bytes) */
struct s_ai_trigger_condition
{
	byte unknown00[0x38];
};

struct s_ai_trigger
{
	char name[0x20];
	byte flags;
	byte unknown21[3];
	short combine_mode;
	byte unknown26[2];
	long condition_count;
	s_ai_trigger_condition *conditions;
};

struct s_scenario_ai_triggers_view
{
	byte unknown000[0x248];
	long trigger_count;
	s_ai_trigger *triggers;
};

/* the triggers that have fired once (ai.cpp) */
extern void *g_ai_trigger_latched_flags;

extern long g_ai_script_context_squad;
long __stdcall hs_start_expression_thread(long arg_0, bool arg_1);

struct s_ai_order_script_reference
{
	byte field_0[0x4c];
	short script_index;
	byte field_4e[0x7c - 0x4e];
};

struct s_ai_trigger_script_entry
{
	byte field_0[0x24];
	long root_expression_index;
};

struct s_scenario_ai_order_scripts
{
	byte field_0[0x1bc];
	s_ai_trigger_script_entry *scripts;
	byte field_1c0[0x244 - 0x1c0];
	s_ai_order_script_reference *orders;
};

// Sets the squad or group as the script context and starts the order script if one is assigned.
// @retail 0x291740
void ai_order_start_script(short arg_0, long arg_1)
{
	s_scenario_ai_order_scripts *local_0 = (s_scenario_ai_order_scripts *)g_scenario;
	s_ai_order_script_reference *local_1 = &local_0->orders[arg_0];
	switch (local_1->script_index)
	{
	case NONE:
		break;
	default:
		g_ai_script_context_squad = arg_1;
		hs_start_expression_thread(local_0->scripts[local_1->script_index].root_expression_index, false);
		break;
	}
}

bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *condition, long squad_group_index, bool *result);
bool ai_squad_condition_is_met(s_ai_trigger_condition *condition, long squad_index, bool *result);

struct s_ai_scene_role
{
	byte field_0[8];
	long variant_count;
	long *variant_names;
};

struct s_ai_scene_partial_cast
{
	long actor_indices[20];
	long variant_names[20];
};

struct s_ai_scene_character_variant
{
	long field_0;
	short model_variant_index;
	short field_6;
	long casting_name;
};

struct s_ai_scene_character_options
{
	byte field_0[0x2c];
	long variant_count;
	s_ai_scene_character_variant *variants;
};

real vocalization_get_player_weight(long arg_0);

// Scores an unused actor for a role, favoring its current variant and choosing an alternative if needed.
// @retail 0x291800
real ai_scene_score_candidate(long arg_0, s_ai_scene_role const *arg_1, s_ai_scene_partial_cast const *arg_2,
	short arg_3, long *arg_4, short *arg_5)
{
	real local_0 = 0.0f;
	s_actor_view *local_2;
	bool local_3;
	*arg_4 = 0;
	*arg_5 = NONE;
	for (short local_1 = 0; local_1 < arg_3; local_1++)
	{
		if (arg_2->actor_indices[local_1] == arg_0)
			goto local_16;
	}
	local_2 = actor_get(arg_0);
	if (local_2->unit_index == NONE)
		goto local_16;
	long local_17 = arg_1->variant_count;
	if (local_17 > 0)
	{
		byte *local_4 = (byte *)object_get(local_2->unit_index);
		long *local_5 = (long *)(local_4 + *(short *)(local_4 + 0x342));
		if (local_5[0] == NONE)
			goto local_16;
		for (short local_6 = 0; local_6 < arg_3; local_6++)
		{
			if (arg_2->variant_names[local_6] == local_5[1])
				goto local_8;
		}
		for (short local_7 = 0; local_7 < local_17; local_7++)
		{
			if (arg_1->variant_names[local_7] == local_5[1])
			{
				*arg_4 = local_5[1];
				goto local_14;
			}
		}
local_8:
		{
			s_ai_scene_character_options *local_9 = (s_ai_scene_character_options *)g_tag_instances[(*(long *)((byte *)local_2 + 0x54)) & 0xffff].bytes;
			long local_20 = local_9->variant_count;
			if (local_20 <= 0)
				goto local_16;
			for (short local_10 = 0; local_10 < local_17; local_10++)
			{
				long const *local_21 = &arg_1->variant_names[local_10];
				for (short local_11 = 0; local_11 < arg_3; local_11++)
				{
					if (arg_2->variant_names[local_11] == *local_21)
						goto local_13;
				}
				for (short local_12 = 0; local_12 < local_20; local_12++)
				{
					s_ai_scene_character_variant const *local_19 = &local_9->variants[local_12];
					if (local_19->casting_name == *local_21)
					{
						*arg_4 = local_19->casting_name;
						*arg_5 = local_19->model_variant_index;
						local_3 = false;
						goto local_15;
					}
				}
local_13:;
			}
			goto local_16;
		}
	}
local_14:
	local_3 = true;
local_15:
	local_0 = vocalization_get_player_weight(local_2->unit_index);
	if (local_3)
		local_0 += 1.0f;
local_16:
	return local_0;
}

struct s_ai_order_trigger_reference
{
	long inverted : 1;
	dword others : 31;
	short trigger_index;
	short unknown06;
};

struct s_ai_order_transition
{
	short result;
	short combine_mode;
	real delay;
	short value;
	short unknown0a;
	long count;
	s_ai_order_trigger_reference *entries;
};

bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

// Tests whether any or all trigger references satisfy the order change after individual inversions.
// @retail 0x290d90
bool ai_order_transition_is_triggered(s_ai_order_transition *group, long squad_index, long squad_group_index)
{
	short count = 0;
	short needed;
	if (group->combine_mode == 0)
		needed = 1;
	else
		needed = (short)group->count;
	for (short i = 0; i < group->count; i++)
	{
		s_ai_order_trigger_reference *entry = &group->entries[i];
		if (entry->trigger_index != NONE &&
			ai_trigger_is_true(entry->trigger_index, squad_index, squad_group_index) != (bool)entry->inverted)
		{
			count++;
			if (count >= needed)
				break;
		}
	}
	return count >= needed;
}

struct s_ai_order_transition_list
{
	byte unknown00[0x74];
	long count;
	s_ai_order_transition *groups;
};

struct s_scenario_ai_order_table
{
	byte unknown00[0x244];
	s_ai_order_transition_list *definitions;
};

// Returns the last qualifying order with its delay in ticks and dialogue choice, or -1 if none qualify.
// @retail 0x290cd0
short ai_order_choose_transition(short index, long squad_index, long squad_group_index, short *ticks, short *value)
{
	s_ai_order_transition_list *definition = &((s_scenario_ai_order_table *)g_scenario)->definitions[index];
	long result = NONE;
	for (short i = 0; i < definition->count; i++)
	{
		s_ai_order_transition *group = &definition->groups[i];
		if (ai_order_transition_is_triggered(group, squad_index, squad_group_index))
		{
			result = group->result;
			if (value)
			{
				short adjusted = group->value;
				*value = adjusted == 0 ? (short)NONE : (short)(adjusted + 0x6e);
			}
			if (ticks)
			{
				*ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * group->delay);
			}
		}
	}
	return (short)result;
}

// @retail 0x291790
short ai_trigger_find_by_name(char const *name)
{
	short result = NONE;
	s_scenario_ai_triggers_view *scenario = (s_scenario_ai_triggers_view *)g_scenario;

	if (scenario)
	{
		short i;
		for (i = 0; i < scenario->trigger_count; i++)
		{
			s_ai_trigger *trigger = &((s_scenario_ai_triggers_view *)g_scenario)->triggers[i];
			if (!_strnicmp(trigger->name, name, 0x20))
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Tests any or all conditions for a squad or group and remembers success for triggers flagged to stay true.
// @retail 0x290e20
bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index)
{
	bool triggered = false;
	s_ai_trigger *trigger = &((s_scenario_ai_triggers_view *)g_scenario)->triggers[trigger_index];

	if ((trigger->flags & 1) && bit_vector_test((dword const *)g_ai_trigger_latched_flags, trigger_index))
		triggered = true;
	if (!triggered)
	{
		short count = 0;
		short needed;
		short i;
		bool result = false;

		if (trigger->combine_mode == 0)
			needed = 1;
		else
			needed = (short)trigger->condition_count;

		for (i = 0; i < trigger->condition_count; i++)
		{
			s_ai_trigger_condition *condition = &trigger->conditions[i];

			if ((squad_group_index != NONE && ai_group_condition_is_met(condition, squad_group_index, &result)) ||
				(squad_index != NONE && ai_squad_condition_is_met(condition, squad_index, &result)) ||
				(squad_index == NONE && squad_group_index == NONE && ai_squad_condition_is_met(condition, NONE, &result)))
			{
				count++;
				if (count >= needed)
					break;
			}
		}

		if (count >= needed)
		{
			triggered = true;
			if (trigger->flags & 1)
				bit_vector_set((dword *)g_ai_trigger_latched_flags, trigger_index, true);
		}
	}
	return triggered;
}

/* the scenario's scenes (0x18 bytes each at +0x174 of g_scenario): a name, the
   trigger conditions that start one and its roles */
struct s_ai_scene_condition
{
	byte flags;
	byte unknown01[3];
	word trigger_index;
	byte unknown06[2];
};

struct s_ai_scene_trigger
{
	short combine_mode;
	byte unknown02[2];
	long condition_count;
	s_ai_scene_condition *conditions;
};

struct s_ai_scene
{
	long name;
	byte flags;
	byte unknown05[3];
	long trigger_count;
	s_ai_scene_trigger *triggers;
	long role_count;
	void *roles;
};

struct s_scenario_ai_scenes_view
{
	byte unknown000[0x170];
	long scene_count;
	s_ai_scene *scenes;
};

/* one assignment of actors to a scene's roles (0x8c bytes) */
struct s_ai_scene_assignment
{
	long actor_indices[10];
	real scores[10];
	long variant_names[10];
	short variant_indices[10];
};

// Tries eligible actors for successive scene roles and saves complete assignments up to the supplied limit.
// @retail 0x2919e0
void __stdcall ai_scene_enumerate_assignments(s_ai_scene *scene, s_ai_scene_assignment *assignments, short *assignment_count, short maximum_count,
	short role_index, short role_count, long ai_index, long ai_index2, long ai_index3)
{
	s_ai_scene_assignment *local_0 = &assignments[*assignment_count];
	s_ai_scene_role *local_1 = &((s_ai_scene_role *)scene->roles)[role_index];
	bool local_2 = role_index + 1 >= role_count;
	long local_3;
	switch (*(short *)((byte *)local_1 + 4))
	{
	case 0: local_3 = ai_index; break;
	case 1: local_3 = ai_index2; break;
	case 2: local_3 = ai_index3; break;
	default: return;
	}
	if (local_3 == NONE)
		return;
	s_ai_actor_iterator local_4;
	s_ai_actor_iterator *iterator = &local_4;
	s_ai_actor_iterator *const &kept = iterator;
	ai_actor_iterator_new(local_3, kept);
	while (ai_actor_iterator_next(&local_4))
	{
		if (*assignment_count >= maximum_count)
			break;
		long local_5;
		short local_6;
		real local_7 = ai_scene_score_candidate(local_4.actor_index, local_1, (s_ai_scene_partial_cast *)local_0, role_index, &local_5, &local_6);
		if (local_7 > 0.0f)
		{
			local_0->actor_indices[role_index] = local_4.actor_index;
			local_0->variant_names[role_index] = local_5;
			local_0->scores[role_index] = local_7;
			local_0->variant_indices[role_index] = local_6;
			if (local_2)
			{
				++*assignment_count;
				if (*assignment_count >= maximum_count)
					break;
				local_0 = &assignments[*assignment_count];
				*local_0 = assignments[*assignment_count - 1];
			}
			else
			{
				ai_scene_enumerate_assignments(scene, assignments, assignment_count, maximum_count, role_index + 1, role_count,
					ai_index, ai_index2, ai_index3);
				local_0 = &assignments[*assignment_count];
			}
		}
	}
}

/* the actors and the units (local views) */
struct s_ai_scene_actor
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x30 - 0x1c];
	short squad_index;
	byte unknown032[0x888 - 0x32];
};

struct s_ai_scene_unit
{
	long definition_index;
	byte unknown004[0x342 - 4];
	short variant_offset;
};

struct s_ai_scene_unit_variant
{
	long name;
	long variant_label;
};

struct s_ai_scene_model_variant
{
	byte unknown00[0x34];
	long name;
};

struct s_ai_scene_model
{
	byte unknown00[0x50];
	long variant_count;
	s_ai_scene_model_variant *variants;
};

/* the scenes that have started once (ai.cpp) */
extern void *g_ai_scene_started_flags;

long ai_index_resolve_actor(long ai_index);
bool joint_command_script_start(short squad_index, short script_index, long *actor_indices, short count);
void __stdcall ai_scene_enumerate_assignments(s_ai_scene *scene, s_ai_scene_assignment *assignments, short *assignment_count, short maximum_count,
	short role_index, short role_count, long ai_index, long ai_index2, long ai_index3);

/* starts a scene (by name) with the actors the ai indices name when its
   trigger conditions hold */
// @retail 0x291b40
bool ai_scene_try_start(long name, short command_script_index, long ai_index, long ai_index2, long ai_index3)
{
	bool result = false;
	s_scenario_ai_scenes_view *scenario = (s_scenario_ai_scenes_view *)g_scenario;
	short scene_index;

	for (scene_index = 0; scene_index < scenario->scene_count; scene_index++)
	{
		s_ai_scene *scene = &scenario->scenes[scene_index];
		if (scene->name == name)
		{
			s_ai_scene_assignment assignments[12];
			short assignment_count = 0;

			if (!(scene->flags & 1) && (((dword *)g_ai_scene_started_flags)[scene_index >> 5] & (1 << (scene_index & 0x1f))))
				goto done;

			if (scene->trigger_count > 0 && scene->triggers->condition_count > 0)
			{
				s_ai_scene_trigger *trigger = scene->triggers;
				short squad_index = NONE;
				short squad_group_index = NONE;
				bool any = trigger->combine_mode == 0;
				bool all;
				short i;

				switch ((dword)ai_index >> 30)
				{
				case 0:
					squad_index = (short)ai_index;
					break;
				case 1:
					squad_group_index = (short)ai_index;
					break;
				case 2:
				case 3:
				{
					long actor_index = ai_index_resolve_actor(ai_index);
					if (actor_index != NONE)
						squad_index = ((s_ai_scene_actor *)g_actors->data)[actor_index & 0xffff].squad_index;
					break;
				}
				}

				all = !any;
				for (i = 0; i < trigger->condition_count; i++)
				{
					s_ai_scene_condition *condition = &trigger->conditions[i];
					bool holds = ai_trigger_is_true(condition->trigger_index, squad_index, squad_group_index);
					if (condition->flags & 1)
						holds = !holds;
					if (holds)
					{
						if (any)
							goto assign;
					}
					else if (!any)
					{
						goto done;
					}
				}
				if (!all)
					goto done;
			}

		assign:
			ai_scene_enumerate_assignments(scene, assignments, &assignment_count, 12, 0, (short)scene->role_count, ai_index, ai_index2, ai_index3);
			if (assignment_count > 0)
			{
				real best_score = 0.0f;
				short best_index = NONE;
				short j;

				for (j = 0; j < assignment_count; j++)
				{
					real score = 0.0f;
					short k;
					for (k = 0; k < scene->role_count; k++)
						score += assignments[j].scores[k];
					if (score > best_score)
					{
						best_score = score;
						best_index = j;
					}
				}

				if (best_index != NONE)
				{
					s_ai_scene_assignment *assignment = &assignments[best_index];
					short k;

					for (k = 0; k < scene->role_count; k++)
					{
						s_ai_scene_actor *actor = &((s_ai_scene_actor *)g_actors->data)[assignment->actor_indices[k] & 0xffff];
						s_ai_scene_unit *unit = (s_ai_scene_unit *)object_get(actor->unit_index);
						short variant_index = assignment->variant_indices[k];
						long variant_label = assignment->variant_names[k];
						if (((s_ai_scene_unit_variant *)((byte *)unit + unit->variant_offset))->variant_label != variant_label &&
							variant_label && variant_index != NONE)
						{
							s_ai_scene_model *model = (s_ai_scene_model *)g_tag_instances[*(long *)(g_tag_instances[unit->definition_index & 0xffff].bytes + 0x38) & 0xffff].bytes;
							if (variant_index >= 0 && variant_index < model->variant_count)
							{
								s_ai_scene_unit *written_unit = (s_ai_scene_unit *)object_get(actor->unit_index);
								s_ai_scene_unit_variant *variant = (s_ai_scene_unit_variant *)((byte *)written_unit + written_unit->variant_offset);
								variant->name = model->variants[variant_index].name;
								variant->variant_label = variant_label;
							}
						}
					}

					bool started = joint_command_script_start(scene_index, command_script_index, assignment->actor_indices, (short)scene->role_count);
					result = started;
					if (started)
						((dword *)g_ai_scene_started_flags)[scene_index >> 5] |= 1 << (scene_index & 0x1f);
				}
			}
			goto done;
		}
	}

	done:
	return result;
}

struct s_ai_trigger_player
{
	byte unknown00[0x2c];
	long object_index;
};

struct s_ai_trigger_unit_position
{
	byte unknown00[0x30];
	point3f position;
};

struct s_ai_trigger_object_header
{
	byte unknown00[8];
	s_ai_trigger_unit_position *object;
};

bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* tests the player units against a trigger volume */
// @retail 0x291670
bool ai_trigger_has_players_inside(short trigger_volume_index, bool all_players)
{
	bool result = false;
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_ai_trigger_player *player;
	while ((player = (s_ai_trigger_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		bool inside = false;
		if (player->object_index != NONE)
		{
			if (trigger_volume_contains_point(trigger_volume_index, &((s_ai_trigger_object_header *)g_object_headers->data)[player->object_index & 0xffff].object->position))
				inside = true;
		}
		if (all_players)
			result &= inside;
		else if (inside)
		{
			result = inside;
			goto local_0;
		}
	}
local_0:
	return result;
}

struct s_ai_trigger_condition_parameters
{
	short condition_type;
	short squad_index;
	short squad_group_index;
	short count_or_tick_limit;
	real value_threshold;
	short trigger_volume_index;
	byte field_e[0x22];
	short script_index;
	short field_32;
	byte is_inverted;
};

struct s_ai_trigger_squad_state
{
	byte field_0[2];
	short state_flags;
	byte field_4[6];
	short unit_count;
	byte field_c[4];
	real average_vitality;
	short field_14;
	short combatant_count;
	byte field_18[0xe];
	signed char maximum_alert_level;
	byte field_27[5];
	long order_start_time;
};

bool squad_is_in_position(long arg_0);
bool squad_is_fully_mounted(long arg_0);
long hs_evaluate_expression_immediately(long arg_0);
bool ai_has_player_in_range(long arg_0, real arg_1);
bool checkpoint_can_save(void);
long game_time_seconds_to_ticks(real arg_0);

// Evaluates one condition for a squad, honoring explicit squad or group references and optional inversion.
// @retail 0x290f60
bool ai_squad_condition_is_met(s_ai_trigger_condition *arg_0, long arg_2, bool *arg_1)
{
	s_ai_trigger_condition_parameters *local_0 = (s_ai_trigger_condition_parameters *)arg_0;
	bool local_1 = false;
	if (local_0->squad_index != NONE)
		arg_2 = local_0->squad_index;
	else if (local_0->squad_group_index != NONE)
		return ai_group_condition_is_met(arg_0, NONE, arg_1);
	s_ai_trigger_squad_state *local_2 = arg_2 != NONE ? (s_ai_trigger_squad_state *)(g_squads->data + (arg_2 & 0xffff) * 0x98) : NULL;
	switch (local_0->condition_type)
	{
	case 0: case 1: case 2: case 3: case 4: case 6:
	case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		if (!local_2 || !(local_2->state_flags & 4))
			goto local_6;
		break;
	}
	switch (local_0->condition_type)
	{
	case 0:
		if (local_2 && local_2->unit_count >= local_0->count_or_tick_limit)
			local_1 = true;
		else
			local_1 = false;
		break;
	case 1:
		if (local_2 && local_2->unit_count <= local_0->count_or_tick_limit)
			local_1 = true;
		else
			local_1 = false;
		break;
	case 2:
		if (local_2 && local_2->average_vitality >= local_0->value_threshold)
			local_1 = true;
		else
			local_1 = false;
		break;
	case 3:
		if (local_2 && local_2->average_vitality <= local_0->value_threshold)
			local_1 = true;
		else
			local_1 = false;
		break;
	case 4:
		if (local_2 && (local_2->state_flags & 0x10))
			local_1 = true;
		else
			local_1 = false;
		break;
	case 5:
		if (local_2 && g_game_time_globals->game_time > local_2->order_start_time + local_0->count_or_tick_limit)
			local_1 = true;
		else
			local_1 = false;
		break;
	case 6:
		break;
	case 7:
		if (local_2 && local_0->script_index != NONE)
		{
			s_ai_trigger_script_entry *local_3 = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[local_0->script_index];
			g_ai_script_context_squad = arg_2 & 0xffff;
			long local_4 = hs_evaluate_expression_immediately(local_3->root_expression_index);
			local_1 = *(bool *)&local_4;
		}
		else
			local_1 = false;
		break;
	case 8:
		if (local_2 && local_0->script_index != NONE)
		{
			s_ai_trigger_script_entry *local_3 = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[local_0->script_index];
			g_ai_script_context_squad = arg_2 & 0xffff;
			long local_4 = hs_evaluate_expression_immediately(local_3->root_expression_index);
			local_1 = !*(bool *)&local_4;
		}
		else
			local_1 = false;
		break;
	case 9:
		if (local_0->trigger_volume_index != NONE)
			local_1 = ai_trigger_has_players_inside(local_0->trigger_volume_index, false);
		else
			*arg_1 = true;
		break;
	case 10:
		if (local_0->trigger_volume_index != NONE)
			local_1 = ai_trigger_has_players_inside(local_0->trigger_volume_index, true);
		else
			*arg_1 = true;
		break;
	case 11:
		if (local_2)
			local_1 = local_2->maximum_alert_level >= local_0->count_or_tick_limit;
		break;
	case 12:
		if (local_2)
			local_1 = local_2->maximum_alert_level <= local_0->count_or_tick_limit;
		break;
	case 13:
		if (arg_2 != NONE)
			local_1 = squad_is_in_position(arg_2);
		break;
	case 14:
		if (arg_2 != NONE)
			local_1 = squad_is_fully_mounted(arg_2);
		break;
	case 15:
		if (local_2)
			local_1 = (local_2->state_flags & 8) != 0;
		break;
	case 16:
		if (local_2)
			local_1 = local_2->combatant_count >= local_0->count_or_tick_limit;
		break;
	case 17:
		if (local_2)
			local_1 = local_2->combatant_count <= local_0->count_or_tick_limit;
		break;
	case 18:
		if (local_2)
			local_1 = ai_has_player_in_range(arg_2 & 0xffff, local_0->value_threshold);
		break;
	case 19:
	{
		long local_5;
		if (g_ai_shared_state->last_player_shot_time == NONE || (local_5 = g_game_time_globals->game_time, local_5 - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(local_0->value_threshold)))
			local_1 = true;
		else
			local_1 = false;
		break;
	}
	case 20:
		local_1 = checkpoint_can_save();
		break;
	default:
		local_1 = false;
		break;
	}
	if (local_0->is_inverted & 1)
		local_1 = !local_1;
local_6:
	return local_1;
}

struct s_ai_trigger_group_state
{
	byte field_0[0x18];
	long order_start_time;
	byte field_1c[7];
	bool is_initialized;
	short unit_count;
	byte field_26[2];
	bool is_on_high_alert;
	byte field_29[3];
	short combatant_count;
	byte field_2e[2];
	real average_vitality;
	short maximum_alert_level;
	byte field_36[2];
};

// Evaluates a condition for a squad group, checking individual squads when the test requires it.
// @retail 0x2912c0
bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *arg_0, long arg_1, bool *arg_2)
{
	bool local_0 = false;
	s_ai_trigger_condition *const *local_8 = &arg_0;
	long const *local_9 = &arg_1;
	bool *const *local_10 = &arg_2;
	s_ai_trigger_condition_parameters *local_1 = (s_ai_trigger_condition_parameters *)*local_8;
	if (local_1->squad_index != NONE)
		return ai_squad_condition_is_met(*local_8, NONE, *local_10);
	long local_2 = local_1->squad_group_index != NONE ? local_1->squad_group_index : *local_9;
	s_ai_trigger_group_state *local_3 = (s_ai_trigger_group_state *)squad_group_get(local_2);
	switch (local_1->condition_type)
	{
	case 0: case 1: case 2: case 3: case 4: case 6:
	case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		if (!local_3 || !local_3->is_initialized)
			goto local_11;
		break;
	}
	s_squad_group_iterator local_4;
	switch (local_1->condition_type)
	{
	case 0: local_0 = local_3->unit_count >= local_1->count_or_tick_limit; break;
	case 1: local_0 = local_3->unit_count <= local_1->count_or_tick_limit; break;
	case 2: local_0 = local_3->average_vitality >= local_1->value_threshold; break;
	case 3: local_0 = local_3->average_vitality <= local_1->value_threshold; break;
	case 4: local_0 = local_3->is_on_high_alert; break;
	case 5: local_0 = g_game_time_globals->game_time > local_3->order_start_time + local_1->count_or_tick_limit; break;
	case 6: break;
	case 7:
		if (local_1->script_index != NONE)
		{
			s_ai_trigger_script_entry *local_12 = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[local_1->script_index];
			g_ai_script_context_squad = (local_2 & 0xffff) | 0x40000000;
			long local_5 = hs_evaluate_expression_immediately(local_12->root_expression_index);
			local_0 = *(bool *)&local_5;
		}
		else
			local_0 = false;
		break;
	case 8:
		if (local_1->script_index != NONE)
		{
			s_ai_trigger_script_entry *local_12 = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[local_1->script_index];
			g_ai_script_context_squad = (local_2 & 0xffff) | 0x40000000;
			long local_6 = hs_evaluate_expression_immediately(local_12->root_expression_index);
			local_0 = !*(bool *)&local_6;
		}
		else
			local_0 = false;
		break;
	case 9:
		if (local_1->trigger_volume_index != NONE) local_0 = ai_trigger_has_players_inside(local_1->trigger_volume_index, false);
		else **local_10 = true;
		break;
	case 10:
		if (local_1->trigger_volume_index != NONE) local_0 = ai_trigger_has_players_inside(local_1->trigger_volume_index, true);
		else **local_10 = true;
		break;
	case 11: if (local_3) local_0 = local_3->maximum_alert_level >= local_1->count_or_tick_limit; break;
	case 12: if (local_3) local_0 = local_3->maximum_alert_level <= local_1->count_or_tick_limit; break;
	case 13:
		if (local_2 != NONE)
		{
			squad_group_begin_subtree_walk(&local_4, local_2);
			local_0 = true;
			while (local_0 && squad_group_advance_subtree_cursor(&local_4))
				local_0 &= squad_is_in_position(local_4.squad_index);
		}
		break;
	case 14:
		if (local_2 != NONE)
		{
			squad_group_begin_subtree_walk(&local_4, local_2);
			local_0 = true;
			while (local_0 && squad_group_advance_subtree_cursor(&local_4))
				local_0 &= squad_is_fully_mounted(local_4.squad_index);
		}
		break;
	case 15:
		if (local_2 != NONE)
		{
			squad_group_begin_subtree_walk(&local_4, local_2);
			local_0 = false;
			s_squad_datum *local_7;
			while ((local_7 = squad_group_advance_subtree_cursor(&local_4)) != NULL)
				if (*((byte *)local_7 + 2) & 8) { local_0 = true; break; }
		}
		break;
	case 16: if (local_3) local_0 = local_3->combatant_count >= local_1->count_or_tick_limit; break;
	case 17: if (local_3) local_0 = local_3->combatant_count <= local_1->count_or_tick_limit; break;
	case 18:
		if (local_3) local_0 = ai_has_player_in_range((local_2 & 0xffff) | 0x40000000, local_1->value_threshold);
		break;
	case 19:
	{
		long local_13;
		local_0 = g_ai_shared_state->last_player_shot_time == NONE || (local_13 = g_game_time_globals->game_time, local_13 - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(local_1->value_threshold));
		break;
	}
	case 20: local_0 = checkpoint_can_save(); break;
	default: local_0 = false; break;
	}
	if (local_1->is_inverted & 1) local_0 = !local_0;
local_11:
	return local_0;
}
