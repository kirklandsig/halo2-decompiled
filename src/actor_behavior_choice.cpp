// @flags /O2 /arch:SSE /Gr
/* Chooses a character's next action by following each behavior group's choice of child.
   Start at actor_behavior_run_decision_step to see how timers and requests affect the choice.
   Start at actor_behavior_tables_initialize to see how each actor class changes the groups' child lists.
   Each level of the actor's stack has a slot for one behavior. actor_behavior.cpp starts and stops them.
   A group chooses among children, a trigger proposes a behavior and an action has no children.
   The chooser passes a candidate slot where a trigger or evaluator can prepare the next behavior's state.
   A decision stamp identifies one decision step. A refusal marked with it lasts for this step alone. */

#include "bit_vector.h"
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "actor_behavior_choice.h"
#include "squads.h"
#include "actor_behavior.h"
#include "character_tag_accessors.h"
#include "command_scripts.h"
#include "object_datum.h"

enum
{
	k_actor_behavior_class_count = 0x14,
	k_behavior_child_node_pool_size = 0x898,
	k_behavior_group_child_limit = 50
};

enum
{
	_insertion_first = 0,
	_insertion_before = 1,
	_insertion_replace = 2,
	_insertion_after = 3,
	_insertion_last = 4
};

enum
{
	_linked_request_before = 0,
	_linked_request_replace = 1,
	_linked_request_after = 2
};

#define k_behavior_state_on_foot_shift 0
#define k_behavior_state_driver_shift 1
#define k_behavior_state_passenger_shift 2
#define k_behavior_state_movement_bit_shift 10

/* A command script, a character's vehicle entry and the character itself can each name a style
   that limits the allowed behavior types. */
struct s_type_mask_definition
{
	byte unknown00[0x38];
	dword enabled_types[k_behavior_type_mask_words];
};

// The low half of the vehicle index selects its header. The lookup stays inline to match the original code.
#define OBJECT_HEADER(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])

/* Stores the requests for each group in this decision step. Each of the three rows has one entry
   per group. The count array has one byte per behavior type and one extra byte.
   A set bit marks a group that has requests. */
s_candidate_table g_actor_behavior_requests[k_slot_request_count];
byte g_actor_behavior_request_counts[k_slot_type_count + 1];
dword g_actor_behavior_requested_groups[k_behavior_type_mask_words];

s_flag_bits g_actor_behavior_default_types;

// This excludes negative results such as NONE. The table has empty entries in range, including zero.
#define BEHAVIOR_TYPE_IN_RANGE(type) ((type) >= 0 && (type) < k_slot_type_count)

/* Tests whether the deciding actor may use this behavior type. Each bit allows one type. */
PRIVATE __forceinline bool behavior_type_bit_set(short behavior_type)
{
	return (g_actor_behavior_allowed_types[behavior_type >> (long)k_behavior_type_word_shift] &
		(1 << (behavior_type & k_behavior_type_bit_mask))) != 0;
}

/* Whether a behavior may run now: it has not been refused in this decision step, its handler allows the
   actor's state, and the actor may use its type. */
#define BEHAVIOR_HANDLER_ENABLED(type) \
	(g_actor_behavior_handler_table[type]->disabled_decision_stamp != g_actor_behavior_decision_stamp && \
		(g_actor_behavior_handler_table[type]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && \
		behavior_type_bit_set(type))

// Merges the actor type's extra children with the group's children and returns the number written, at most 50.
// Each entry waits its turn in list order. Its kind in s_candidate_entry determines where it goes.
// An _insertion_before entry holds back all later entries because this function never inserts it.
// @retail 0x1a6ea0
short actor_behavior_merge_children(s_action_node **out, s_candidate_list *list, s_action_node *nodes, short node_count)
{
	short last_node_key = g_actor_behavior_result_none;
	short override_index = 0;
	short out_count = 0;
	short node_index = 0;
	short override_count = 0;

	if (list)
		override_count = list->count;

	do
	{
		s_candidate_entry *entry = 0;

		// Only the next class override can claim this position.
		if (override_index < override_count)
		{
			entry = &list->entries[override_index];
			switch (entry->kind)
			{
			case _insertion_first:
				break;
			case _insertion_before:
				// This override blocks itself and all later overrides.
				entry = 0;
				break;
			case _insertion_after:
				if (last_node_key != entry->key)
					entry = 0;
				break;
			case _insertion_replace:
				if (nodes[node_index].type == entry->key)
					node_index++;
				else
					entry = 0;
				break;
			case _insertion_last:
				if (node_index < node_count)
					entry = 0;
				break;
			default:
				entry = 0;
				break;
			}
		}

		// The output points into the override list or the group's original child table.
		if (entry)
		{
			out[out_count] = &entry->node;
			override_index++;
		}
		else
		{
			// Later overrides can follow the last original child kept.
			if (node_index >= node_count)
				break;
			out[out_count] = &nodes[node_index];
			last_node_key = nodes[node_index].type;
			node_index++;
		}
		out_count++;
	}
	while (out_count < k_behavior_group_child_limit);
	return out_count;
}

// Marks each handler on the actor's stack with a new stamp, regardless of the slot's running state.
// This counter advances on each walk of the stack, independently of the decision stamp.
// @retail 0x1a6f70
void actor_behavior_stamp_running(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long stamp = ++g_actor_behavior_running_stamp;
	short level = 0;

	if (owner->current >= 0)
	{
		do
		{
			short type = owner->slots[level].type;

			if (BEHAVIOR_TYPE_IN_RANGE(type))
				g_actor_behavior_handler_table[type]->running_stamp = stamp;
			level++;
		}
		while (level <= owner->current);
	}
}

// Evaluates the running child and returns continue, an eligible replacement type, abort to end
// the group or NONE to choose again. out_selected_type gets the current or proposed type, or NONE.
// A child that asks to stop or switch gets state 1 (stopped), even if its replacement cannot run.
// @retail 0x1a7030
short actor_behavior_evaluate_child(long owner_index, short slot_index, long candidate_slot_address,
	short *out_selected_type)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot *slot = &owner->slots[slot_index];
	s_slot *child_slot = &owner->slots[slot_index + 1];
	short result = g_actor_behavior_result_none;
	short selected = NONE;

	if (child_slot->state == _slot_running && BEHAVIOR_TYPE_IN_RANGE(child_slot->type) &&
		slot->child_index != NONE && BEHAVIOR_HANDLER_ENABLED(child_slot->type))
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[child_slot->type];
		short evaluation_result;

		// Without an evaluation callback, the result is continue.
		// A callback that returns NONE stops the child.
		if (handler->evaluate_argument)
			evaluation_result = handler->evaluate_argument(owner_index, child_slot, candidate_slot_address);
		else
			evaluation_result = g_actor_behavior_result_continue;

		if (evaluation_result == g_actor_behavior_result_continue)
		{
			selected = child_slot->type;
			result = evaluation_result;
		}
		else
		{
			// The child stops even if its replacement cannot run.
			child_slot->state = _slot_stopped;
			if (BEHAVIOR_TYPE_IN_RANGE(evaluation_result))
			{
				if (BEHAVIOR_HANDLER_ENABLED(evaluation_result))
				{
					selected = evaluation_result;
					result = evaluation_result;
				}
				else
				{
					slot->child_index = NONE;
					result = g_actor_behavior_result_none;
				}
			}
			else
			{
				slot->child_index = NONE;
				// An ordinary stop leaves the group free to choose again.
				if (evaluation_result == g_actor_behavior_result_abort)
					result = evaluation_result;
				else
					result = g_actor_behavior_result_none;
			}
		}
	}
	else
	{
		slot->child_index = NONE;
	}

	*out_selected_type = selected;
	return result;
}

// Puts this request first in the child's chain and marks it to run before the child.
PRIVATE __forceinline void behavior_node_insert_after(s_action_node *element, s_action_node *node)
{
	node->next = element->next;
	element->next = node;
	node->order = _linked_request_before;
}

/* Inserts the request before any other request of the same or higher order. */
PRIVATE __forceinline void behavior_node_insert_by_order(s_action_node *element, s_action_node *node, short node_order)
{
	if (element->next)
	{
		do
		{
			if (!element->next || element->next->order >= node_order)
			{
				node->next = element->next;
				element->next = node;
				break;
			}
			element = element->next;
		}
		while (element);
	}
	else
	{
		node->next = 0;
		element->next = node;
	}
	node->order = node_order;
}

// Links requests to children and returns true if the group has any requests, even unmatched ones.
// order puts a request before the child (0), in its place (1) or after it (2).
// Even a skipped or losing replacement rules out the child and requests after it.
// @retail 0x1a71f0
bool actor_behavior_link_requests(short count, short group_type, s_action_node **list)
{
	bool result = false;

	if (g_actor_behavior_requested_groups[group_type >> (long)k_behavior_type_word_shift] &
		(1 << (group_type & k_behavior_type_bit_mask)))
	{
		result = true;
		short reset_index;

		// Discard request links left by earlier decisions.
		for (reset_index = 0; reset_index < count; reset_index++)
			list[reset_index]->next = 0;

		long row;

		for (row = 0; row < g_actor_behavior_request_counts[group_type]; row++)
		{
			s_candidate_entry *entry = &g_actor_behavior_requests[row].entries[group_type];
			s_action_node *node = &entry->node;

			// Requests to go first or last need no match.
			if (entry->kind == _insertion_first)
			{
				behavior_node_insert_after(list[0], node);
			}
			else if (entry->kind == _insertion_last)
			{
				behavior_node_insert_by_order(list[count - 1], node, _linked_request_after);
			}
			else
			{
				short child_index;

				// Only the first matching child gets the request.
				for (child_index = 0; child_index < count; child_index++)
				{
					s_action_node *element = list[child_index];

					if (element->type == entry->key)
					{
						if (entry->kind == _insertion_before)
							behavior_node_insert_after(element, &entry->node);
						else if (entry->kind == _insertion_replace)
							behavior_node_insert_by_order(element, &entry->node, _linked_request_replace);
						else if (entry->kind == _insertion_after)
							behavior_node_insert_by_order(element, &entry->node, _linked_request_after);
						break;
					}
				}
			}
		}
	}
	return result;
}

/* For each behavior group and actor type, actor_behavior_tables_initialize records the first index
   in g_actor_behavior_child_nodes and the number of children. */
struct s_action_table_entry
{
	short index;
	char count;
	byte unknown03;
};

s_action_table_entry g_actor_behavior_children_table[k_slot_type_count][k_actor_behavior_class_count];
s_action_node *g_actor_behavior_child_nodes[k_behavior_child_node_pool_size];

/* Eight of the 20 actor types add or replace children by behavior group here.
   Replacing a child with NONE leaves a node that can stop actor_behavior_choose_best_child
   when selected_type is also NONE. */
#define CANDIDATE(kind, key, node_key, timer_index, delay_seconds) \
	{ kind, key, { node_key, k_child_can_interrupt_flag, timer_index, { 0 }, delay_seconds, 0, 0 } }

s_candidate_entry g_actor_behavior_elite_root_overrides_table[1] =
{
	CANDIDATE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_candidate_entry g_actor_behavior_elite_standby_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_elite_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_elite_root_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_elite_standby_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_grunt_root_overrides_table[1] =
{
	CANDIDATE(_insertion_after, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_candidate_entry g_actor_behavior_grunt_standby_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_provoke_ally, NONE, 0.0f)
};
s_candidate_entry g_actor_behavior_grunt_combat_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_grunt_override_lists_table[3] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_grunt_root_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_grunt_standby_overrides_table, 1 },
	{ _behavior_combat, { 0 }, g_actor_behavior_grunt_combat_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_jackal_root_overrides_table[1] =
{
	CANDIDATE(_insertion_after, _behavior_command_script, _behavior_hold_formation, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_jackal_override_lists_table[1] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_jackal_root_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_bugger_cover_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_cover_wait, _group_start_timer, k_group_start_unused_delay)
};
s_candidate_entry g_actor_behavior_bugger_standby_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_point_circuit, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_bugger_override_lists_table[2] =
{
	{ _behavior_cover_group, { 0 }, g_actor_behavior_bugger_cover_overrides_table, 1 },
	{ _behavior_standby, { 0 }, g_actor_behavior_bugger_standby_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_marine_combat_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_deploy_weapon, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_marine_override_lists_table[1] =
{
	{ _behavior_combat, { 0 }, g_actor_behavior_marine_combat_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_flood_root_overrides_table[2] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_release_creature, NONE, 0.0f),
	CANDIDATE(_insertion_replace, _behavior_cover_group, _behavior_group_assault, NONE, 0.0f)
};
s_candidate_entry g_actor_behavior_flood_search_overrides_table[1] =
{
	CANDIDATE(_insertion_replace, _behavior_hold_position, NONE, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_flood_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_flood_root_overrides_table, 2 },
	{ _behavior_joint_search, { 0 }, g_actor_behavior_flood_search_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_sentinel_root_overrides_table[1] =
{
	CANDIDATE(_insertion_first, NONE, _behavior_choose_weapon, NONE, 0.0f)
};
s_candidate_entry g_actor_behavior_sentinel_combat_overrides_table[1] =
{
	CANDIDATE(_insertion_replace, _behavior_melee, _behavior_vehicle_melee, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_sentinel_override_lists_table[2] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_sentinel_root_overrides_table, 1 },
	{ _behavior_combat, { 0 }, g_actor_behavior_sentinel_combat_overrides_table, 1 }
};

s_candidate_entry g_actor_behavior_juggernaut_root_overrides_table[1] =
{
	CANDIDATE(_insertion_replace, _behavior_cover_group, _behavior_taunt, NONE, 0.0f)
};
s_candidate_list g_actor_behavior_juggernaut_override_lists_table[1] =
{
	{ _behavior_top, { 0 }, g_actor_behavior_juggernaut_root_overrides_table, 1 }
};

struct s_candidate_group
{
	s_candidate_list *lists;
	short count;
	byte unknown06[2];
};

s_candidate_group g_actor_behavior_overrides_table[k_actor_behavior_class_count] =
{
	{ g_actor_behavior_elite_override_lists_table, 2 },
	{ g_actor_behavior_jackal_override_lists_table, 1 },
	{ g_actor_behavior_grunt_override_lists_table, 3 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_marine_override_lists_table, 1 },
	{ 0, 0 },
	{ g_actor_behavior_flood_override_lists_table, 2 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_sentinel_override_lists_table, 2 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ g_actor_behavior_bugger_override_lists_table, 2 },
	{ g_actor_behavior_juggernaut_override_lists_table, 1 },
};

/* Builds each group's child list for every actor class, merging the class overrides with the group's
   own children. Each list occupies a consecutive range in g_actor_behavior_child_nodes. */
// @retail 0x1a6d80
void actor_behavior_tables_initialize(void)
{
	short node_index = 0;
	short behavior_class;

	for (behavior_class = 0; behavior_class < k_actor_behavior_class_count; behavior_class++)
	{
		s_candidate_list *lists[k_slot_type_count];
		short override_index;
		short type;

		// Each override list names the group it changes.
		memset(lists, 0, sizeof(lists));
		for (override_index = 0; override_index < g_actor_behavior_overrides_table[behavior_class].count; override_index++)
			lists[g_actor_behavior_overrides_table[behavior_class].lists[override_index].type] =
				&g_actor_behavior_overrides_table[behavior_class].lists[override_index];

		// Only group handlers have a child list after the common header.
		for (type = 0; type < k_slot_type_count; type++)
		{
			s_slot_group_handler *handler = (s_slot_group_handler *)g_actor_behavior_handler_table[type];

			if (handler && handler->head.kind == _slot_group)
			{
				s_action_node *nodes[k_behavior_group_child_limit];
				// s_action_node reads the child table with a pointer for the next request.
				short count = actor_behavior_merge_children(nodes, lists[type],
					(s_action_node *)handler->children, (short)handler->child_count);

				g_actor_behavior_children_table[type][behavior_class].index = node_index;
				g_actor_behavior_children_table[type][behavior_class].count = (char)count;
				if (count > 0)
				{
					memcpy(&g_actor_behavior_child_nodes[node_index], nodes, count * sizeof(s_action_node *));
					node_index += count;
				}
			}
			else
			{
				g_actor_behavior_children_table[type][behavior_class].index = NONE;
				g_actor_behavior_children_table[type][behavior_class].count = 0;
			}
		}
	}
}

// Returns the group's children for the owner's actor type, sets count and links matching requests.
// has_requests includes unmatched requests. When false, ignore links left from earlier decisions.
// @retail 0x1a73c0
s_action_node **actor_behavior_get_children(long owner_index, short group_type, bool *has_requests, short *count)
{
	s_actor_view *owner = actor_get(owner_index);
	s_slot_handler const &handler = *g_actor_behavior_handler_table[group_type];
	s_action_node **nodes = &g_actor_behavior_child_nodes[g_actor_behavior_children_table[group_type][owner->behavior_class].index];
	short node_count = g_actor_behavior_children_table[group_type][owner->behavior_class].count;

	*has_requests = actor_behavior_link_requests(node_count, handler.index, nodes);
	*count = node_count;
	return nodes;
}

// Writes the behavior type and priority offered by a child or request, or NONE and 0 if blocked.
// A trigger offers the type it selects at priority 3, or NONE and 0 without an eligible selection.
// Timer -2 allows only the group's starting tick. NONE skips timing. Actor timers 0 to 13 allow an
// immediate first check. Each check restarts the shared timer even if the child loses. More than the delay must pass
// before the next check.
// @retail 0x1a7430
void actor_behavior_get_child_priority(long owner_index, s_action_node *candidate, short *out_type, short *out_priority,
	s_slot *group_slot, long candidate_slot_address)
{
	short type = candidate->type;

	*out_type = NONE;
	*out_priority = k_actor_priority_none;
	if (!BEHAVIOR_TYPE_IN_RANGE(type))
		return;

	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	// Respect earlier refusals, the actor's state and its style.
	// The eligibility tests here and in the decision loop stay written out to match the original code.
	if (g_actor_behavior_handler_table[type]->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
		(g_actor_behavior_state_mask & handler->mask) != g_actor_behavior_state_mask ||
		!(g_actor_behavior_allowed_types[type >> (long)k_behavior_type_word_shift] &
			(1 << (type & k_behavior_type_bit_mask))))
		return;

	s_actor_view *owner = actor_get(owner_index);
	short timer = candidate->timer_index;
	s_game_time_globals *time = g_game_time_globals;

	// Timers limit checks to group startup or enforce a delay.
	if (timer != NONE)
	{
		if (timer == _group_start_timer && group_slot->time == time->game_time)
		{
			// On the first tick this child needs no delay check.
		}
		else if (candidate->timer_index >= 0 && candidate->timer_index < k_actor_child_timer_count)
		{
			long last_time = owner->times[timer];

			if (last_time != NONE && !((real)(time->game_time - last_time) * g_game_time_globals->seconds_per_tick > candidate->delay_seconds))
				return;
		}
		else
		{
			return;
		}
	}

	// A trigger can act without selecting a behavior. Its query follows the five shared handler fields.
	if (handler->kind == _slot_trigger)
	{
		short result = ((s_slot_trigger_handler *)handler)->query(owner_index, candidate_slot_address);

		if (BEHAVIOR_TYPE_IN_RANGE(result) && BEHAVIOR_HANDLER_ENABLED(result))
		{
			*out_type = result;
			*out_priority = k_actor_priority_high;
		}
	}
	else
	{
		*out_type = type;
		if (handler->priority)
			*out_priority = handler->priority(owner_index);
		else
			*out_priority = k_actor_priority_none;
	}

	// Reset the actor timer even if the query returns NONE or the child loses.
	timer = candidate->timer_index;
	if (timer >= 0 && timer < k_actor_child_timer_count)
		owner->times[timer] = g_game_time_globals->game_time;
}

// Returns the bits of the actor's state: one for its alert state, and bit 12 for a passenger, bit 11 for a
// driver or bit 10 for any other.
// @retail 0x1a7ad0
dword actor_behavior_get_state_mask(long owner_index)
{
	s_actor_view *owner = actor_get(owner_index);
	long seat_shift = k_behavior_state_on_foot_shift;

	if (owner->is_passenger)
		seat_shift = k_behavior_state_passenger_shift;
	else if (owner->is_driver)
		seat_shift = k_behavior_state_driver_shift;
	return (1 << owner->alert_state_low_byte) | ((1 << (byte)seat_shift) << k_behavior_state_movement_bit_shift);
}

// Writes the set of behavior types the actor may use. A style specifies which types it allows.
// Starts with the command script's style override, the squad's allowed types or all types, in that order.
// A vehicle style restricts this set unless the actor is in a boarding seat. Without an applicable vehicle
// style, the character's own style restricts the set if present.
// @retail 0x1a7b30
void actor_behavior_get_allowed_types(long owner_index, s_flag_bits *result)
{
	s_actor_view *owner = actor_get(owner_index);
	s_tag_instance *tags = g_tag_instances;
	s_command_script *command_script;
	long command_script_index = owner->first_command_script_index;

	// The script lookup stays inline to match the original code.
	// The tag table stores both styles and character definitions as untyped bytes.
	if (command_script_index != NONE &&
		(command_script = (s_command_script *)(g_command_scripts->data +
			(command_script_index & k_command_script_index_mask) * sizeof(s_command_script)))->has_style_override)
	{
		s_type_mask_definition *mask = (s_type_mask_definition *)tags[command_script->style_tag_index & k_tag_index_mask].bytes;
		memcpy(result, mask->enabled_types, sizeof(*result));
	}
	else if (owner->squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(owner->squad_index);
		memcpy(result, squad->enabled_types, sizeof(*result));
	}
	else
	{
		*result = g_actor_behavior_default_types;
	}

	if (owner->vehicle_index != NONE && !owner->is_in_boarding_seat)
	{
		s_object_common_datum *vehicle = OBJECT_HEADER(owner->vehicle_index)->object;
		s_character_vehicle_entry *vehicle_entry = actor_get_character_vehicle_entry(owner_index, vehicle->definition_index);

		if (vehicle_entry && vehicle_entry->style_tag_index != NONE)
		{
			bit_vector_intersect(result->words,
				((s_type_mask_definition *)tags[vehicle_entry->style_tag_index & k_tag_index_mask].bytes)->enabled_types,
				result->words, k_slot_type_count);
			return;
		}
	}

	s_character_definition *character_definition = (s_character_definition *)tags[owner->character_index & k_tag_index_mask].bytes;

	if (character_definition->style_tag_index != NONE)
	{
		bit_vector_intersect(result->words, result->words,
			((s_type_mask_definition *)tags[character_definition->style_tag_index & k_tag_index_mask].bytes)->enabled_types, k_slot_type_count);
	}
}

// Follows each group's choice from the actor root (1) or swarm root (0x72) until an action accepts or the search backs
// out of the root. A group that chooses no child or an unavailable child is disabled for this step. A child that cannot
// fit on the stack or fails to start is disabled so its parent can try again. Blocking retreat disables the retreat group.
// @retail 0x1a7cc0
void __stdcall actor_behavior_run_decision_step(long actor_index)
{
	s_actor_view *owner = actor_get(actor_index);
	short level = 0;
	bool started = false;

	g_actor_behavior_decision_stamp++;
	// The style mask fills the whole array of permission words.
	actor_behavior_get_allowed_types(actor_index, (s_flag_bits *)g_actor_behavior_allowed_types);
	g_actor_behavior_state_mask = actor_behavior_get_state_mask(actor_index);

	// Group the queued requests by parent behavior. Queue priority decides which requests
	// survive a full queue. Each surviving behavior gets its own priority when evaluated.
	memset(g_actor_behavior_requested_groups, 0, sizeof(g_actor_behavior_requested_groups));
	for (short request_index = 0; request_index < k_slot_request_count; request_index++)
	{
		s_slot_entry *entry = &owner->behavior_requests[request_index];

		if (entry->type != NONE)
		{
			if (!(g_actor_behavior_requested_groups[entry->group_type >> (long)k_behavior_type_word_shift] &
				(1 << (entry->group_type & k_behavior_type_bit_mask))))
			{
				g_actor_behavior_requested_groups[entry->group_type >> (long)k_behavior_type_word_shift] |=
					1 << (entry->group_type & k_behavior_type_bit_mask);
				g_actor_behavior_request_counts[entry->group_type] = 0;
			}
			s_candidate_entry *candidate =
				&g_actor_behavior_requests[g_actor_behavior_request_counts[entry->group_type]].entries[entry->group_type];
			candidate->kind = entry->insertion_mode;
			candidate->key = entry->reference_behavior_type;
			candidate->node.type = entry->type;
			candidate->node.can_interrupt = true;
			candidate->node.timer_index = NONE;
			candidate->node.delay_seconds = 0.0f;
			candidate->node.next = NULL;
			g_actor_behavior_request_counts[entry->group_type]++;
		}
	}
	if (owner->is_retreat_blocked)
		g_actor_behavior_handler_table[_behavior_retreat_group]->disabled_decision_stamp = g_actor_behavior_decision_stamp;

	// The walk descends through chosen children and backs up one level when an action refuses.
	while (!started && level >= 0)
	{
		s_slot *slot = &owner->slots[level];
		short type = slot->type;

		if (!BEHAVIOR_TYPE_IN_RANGE(type))
		{
			type = owner->is_swarm ? _behavior_swarm_root : _behavior_top;
			if (!actor_behavior_start_at_level(actor_index, type, NULL, 0))
			{
				level--;
				continue;
			}
		}

		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		s_slot *current = level < k_actor_behavior_depth ? slot : NULL;

		// Give the parent another choice when this behavior cannot run.
		if (!BEHAVIOR_HANDLER_ENABLED(type))
		{
			level--;
			continue;
		}
		if (current->state == _slot_stopped)
		{
			handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			level--;
		}
		else if (handler->kind == _slot_action)
		{
			// Skip a refused action for the rest of this decision.
			// The action's decision callback is optional. Without it the action accepts.
			t_slot_start decision_check = ((s_slot_action_handler *)handler)->on_decision;

			if (!decision_check || decision_check(actor_index, current))
			{
				started = true;
			}
			else
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				current->state = _slot_failed;
				level--;
			}
		}
		else
		{
			// A group can keep its child or choose another.
			s_slot candidate_slot;
			memset(&candidate_slot, 0, sizeof(candidate_slot));
			// The choice callback receives the full slot address even where its declaration says bool.
			short choice = ((short (__stdcall *)(long, short, s_slot *))((s_slot_group_handler *)handler)->choose)(
				actor_index, level, &candidate_slot);

			if (choice == g_actor_behavior_result_none)
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}

			short next_type;
			s_slot_handler *next_handler;

			if (choice == g_actor_behavior_result_continue)
			{
				next_type = owner->slots[level + 1].type;
				next_handler = g_actor_behavior_handler_table[next_type];
			}
			else
			{
				next_type = choice;
				next_handler = g_actor_behavior_handler_table[choice];
			}

			// Even a continuing child must still be eligible.
			if (next_handler->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
				(next_handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
				!(g_actor_behavior_allowed_types[next_type >> (long)k_behavior_type_word_shift] &
					(1 << (next_type & k_behavior_type_bit_mask))))
			{
				handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				level--;
				continue;
			}
			if (choice == g_actor_behavior_result_continue)
			{
				level++;
				continue;
			}

			// A new child may need a parent higher up. The insertion test takes the slot owner's view of the actor.
			short start_level = actor_behavior_get_insert_level(choice, (s_slot_owner_entry *)owner, level);

			if (start_level != NONE && actor_behavior_start_at_level(actor_index, choice, &candidate_slot, start_level))
			{
				level = start_level;
				continue;
			}
			next_handler->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			/* With no level left, start_level is NONE and this writes in front of the first slot. */
			(start_level < k_actor_behavior_depth ? &owner->slots[start_level] : NULL)->state = _slot_failed;
		}
	}

	// Request timers advance only after an action accepts.
	if (started)
	{
		actor_behavior_tick_requests(actor_index);
		actor_behavior_stamp_running(actor_index);
	}
}

// Returns the slot at a valid level supplied by the caller, whether running or not.
static inline s_slot *actor_slot_get(long actor_index, short level)
{
	return &actor_get(actor_index)->slots[level];
}

/* Returns the first behavior above priority 1, else the first at 1, else NONE. Writes the winning score and index,
   or 0 and NONE. Searches from first to last - 1. A child matching selected_type sets slot->child_index and ends the
   search, even for NONE. A replacement skips that test, the child and requests after it. Only requests and
   children allowed to interrupt can challenge a selection. skip_first skips scoring the first child and requests
   before or in place of it. A winning request uses the index of the child it is linked to. */
// @retail 0x1a75f0
short actor_behavior_choose_best_child(long actor_index, s_action_node **nodes, short first, short last, s_slot *slot,
	long candidate_slot_address, short selected_type, bool has_requests, bool skip_first, short *out_score, short *out_index)
{
	short best_result = g_actor_behavior_result_none;
	short best_score = k_actor_priority_none;
	short best_index = NONE;
	short node_index;

	for (node_index = first; node_index < last; node_index++)
	{
		s_action_node *request = NULL;
		short result;
		short score;

		// Consider requests that precede or replace this child.
		if (has_requests)
		{
			request = nodes[node_index]->next;
			if (request)
			{
				bool replaced = false;

				do
				{
					if (request->order >= _linked_request_after)
						break;
					if (!skip_first || node_index != first)
					{
						actor_behavior_get_child_priority(actor_index, request, &result, &score, slot, candidate_slot_address);
						if (score > best_score)
						{
							best_result = result;
							best_score = score;
							best_index = node_index;
							if (score > k_actor_priority_minimum)
								goto done;
						}
					}
					if (request->order == _linked_request_replace)
						replaced = true;
					request = request->next;
				}
				while (request);
				// A replacement also rules out requests after this child.
				if (replaced)
					continue;
			}
		}

		s_action_node *node = nodes[node_index];

		// Stop at the selected behavior before considering later children.
		if (selected_type == node->type)
		{
			slot->child_index = node_index;
			goto done;
		}
		// A nonzero low byte of flags sets can_interrupt. The child needs priority above 1 to take over.
		if ((!skip_first || node_index != first) && (selected_type == NONE || node->can_interrupt))
		{
			actor_behavior_get_child_priority(actor_index, node, &result, &score, slot, candidate_slot_address);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > k_actor_priority_minimum)
					goto done;
			}
		}
		// Skipping the child's score still allows requests after it.
		for (; request; request = request->next)
		{
			actor_behavior_get_child_priority(actor_index, request, &result, &score, slot, candidate_slot_address);
			if (score > best_score)
			{
				best_result = result;
				best_score = score;
				best_index = node_index;
				if (score > k_actor_priority_minimum)
					goto done;
			}
		}
	}
done:
	*out_score = best_score;
	*out_index = best_index;
	return best_result;
}

/* Chooses the next child in order. Returns its type, continue to keep the current child or NONE to end the group.
   The child can abort the group or name an eligible replacement. With no saved index, the search starts at the beginning.
   Otherwise, if later children exist, the search tries requests after the saved child first. */
// @retail 0x1a77a0
short actor_behavior_choose_sequential(long actor_index, long candidate_slot_address, short level)
{
	short selected_type;
	short score;
	short count = 0;
	short chosen_index = NONE;
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot_address, &selected_type);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes,
				current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot_address,
				NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* Chooses the next child in cyclic order. Returns its type, continue to keep the current child or NONE to end the
   group. The child can abort or name an eligible replacement. Without a saved index, the search starts at the
   beginning. If later children exist, it tries requests after the saved child first, then those children. It wraps to
   earlier children if needed. */
// @retail 0x1a78a0
short actor_behavior_choose_looping(long actor_index, long candidate_slot_address, short level)
{
	long saved_actor_index = actor_index;
	s_slot *slot = actor_slot_get(saved_actor_index, level);
	short current_child_index = slot->child_index;
	short count = 0;
	short chosen_index = NONE;
	// The unused selected type shares the low half of the original actor_index parameter.
	short result = actor_behavior_evaluate_child(saved_actor_index, level, candidate_slot_address, (short *)&actor_index);

	if (result == g_actor_behavior_result_abort)
		result = g_actor_behavior_result_none;
	else if (result == g_actor_behavior_result_none)
	{
		bool has_requests;
		short score;
		s_action_node **nodes = actor_behavior_get_children(saved_actor_index, slot->type, &has_requests, &count);

		if (current_child_index < count - 1)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes,
				current_child_index == NONE ? 0 : current_child_index, count, slot, candidate_slot_address,
				NONE, has_requests, current_child_index != NONE, &score, &chosen_index);
		if (result == g_actor_behavior_result_none && current_child_index > 0)
			result = actor_behavior_choose_best_child(saved_actor_index, nodes, 0, current_child_index, slot,
				candidate_slot_address, NONE, has_requests, false, &score, &chosen_index);
		if (result != g_actor_behavior_result_none)
			slot->child_index = chosen_index;
	}
	return result;
}

/* Chooses the group's next behavior by priority. Returns its type, continue to keep the child or NONE to end the group.
   Only earlier requests or children allowed to interrupt can override the child's choice, and only above priority 1.
   The caller passes the new slot's address in candidate_slot, so it is read as a long. */
// @retail 0x1a79e0
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short count = 0;
	s_slot *slot = actor_slot_get(actor_index, level);
	short selected_type;
	short result = actor_behavior_evaluate_child(actor_index, level, *(long *)&candidate_slot, &selected_type);

	if (result == g_actor_behavior_result_abort)
		return g_actor_behavior_result_none;

	bool has_requests;
	short score;
	short chosen_index;
	s_action_node **nodes = actor_behavior_get_children(actor_index, slot->type, &has_requests, &count);
	short choice = actor_behavior_choose_best_child(actor_index, nodes,
		0, selected_type == NONE ? count : slot->child_index, slot, *(long *)&candidate_slot,
		selected_type, has_requests, false, &score, &chosen_index);

	if ((result == g_actor_behavior_result_none && score > k_actor_priority_none) || score > k_actor_priority_minimum)
	{
		slot->child_index = chosen_index;
		return choice;
	}
	return result;
}
