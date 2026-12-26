// @flags /O2 /Ob1 /arch:SSE /Gr
/* Chooses who speaks which line of dialogue for an event and runs the queues for both sides.
   Start at vocalization_collect_event_candidates and vocalization_queues_update, near the end.
   Also handles machine portals, path points that move with an object's nodes, and the wind of a level. */

#include "object_kinds.h"
#include "string_handles.h"
#include "squads.h"
#include "scenario_squads.h"
#include "vocalization_records.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "structure_cluster_portals.h"
#include "real_math_types.h"
#include "data_array.h"
#include "collision_model_lookup.h"
#include "object_iterator.h"
#include "matrix_products.h"
#include "path_point_positions.h"
#include "level_wind.h"
#include "game_time_delay.h"
#include "vector_magnitudes.h"
#include "vector_angles.h"
#include "slot_handler.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#include "x87_round.h"
#include "record_pool.h"
#include "vocalization_queue.h"
#include "object_queries.h"
#include "ai.h"
#include "unit_weapon_queries.h"
#include "quaternion_and_segment_math.h"
#include "ai_assault_and_references.h"
#include "simulation_entity_create.h"
#include "render_light_setup.h"
#include "actor_props.h"
#include "actor_path_following.h"
#include "actor_path_maneuvers.h"
#include "unit_animation_control.h"
#include "game_time_conversion.h"
#include "squad_management.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior.h"
#include "aim_assist_and_behavior_choice.h"
#include "unit_spoken_lines.h"
#include "actor_styles.h"
#include "game_allegiances.h"
#include "actor_behavior_vehicle_enter.h"
#include "actor_leader_types.h"
#include "actor_lifecycle.h"
#include "vocalization_conditions.h"
#include "vocalization_listeners.h"
#include "vocalization_selection.h"
#include "ai_script_commands.h"
#include "ai_actor_traversal.h"
#include "units.h"
#include "ai_team_sides.h"
#include "ai_joint_behaviors.h"
#include "command_scripts.h"
#include "object_tag_definitions.h"
#include "structure_geometry.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

enum
{
	k_simultaneous_line_window_ticks = 3,
	k_minimum_speaker_age_seconds = 3,
	k_same_speaker_interrupt_priority = 11,
	k_wait_for_notification_priority = 12,
	k_first_protected_line_priority = 10,
	k_last_tie_interrupt_priority = 14,
	k_dead_speaker_priority = 15,
	k_gesture_look_priority = 1,
	k_dialogue_rule_group_limit = 200,
	_dialogue_reached_cover = 138,
	_dialogue_ranged_attack = 150,
	_dialogue_allegiance_announcement = 194,
	_dialogue_alliance_intact = 196
};

enum
{
	k_rule_know_target = 1,
	k_rule_know_source = 2,
	k_rule_require_friendly_or_grouped_bit = 2,
	k_rule_target_is_current = 8,
	k_rule_source_is_current = 0x10,
	k_rule_enemy_requires_player_source = 0x20,
	k_rule_require_search = 0x40,
	k_rule_require_player_order = 0x80,
	k_rule_check_source_representation = 0x100,
	k_unit_camouflage_active_bit = 3,
	k_target_player_order_bit = 4,
	k_dialogue_joint_search = 0x1b,
	k_dialogue_target_search = 0x22,
	k_behavior_group_handler = 1,
	k_behavior_leaf_handler = 2,
	k_first_known_prop_state = 1,
	k_last_known_prop_state = 2
};

enum
{
	_relation_no_teams = 0,
	_relation_unspecified = 2,
	_relation_nonenemy = 3,
	_relation_hostile = 4,
	_relation_hostile_allies = 5
};

enum e_dialogue_distance_test
{
	_distance_to_one = 1,
	_distance_one_to_two_and_a_half,
	_distance_two_and_a_half_to_five,
	_distance_five_to_ten,
	_distance_over_ten,
	_distance_near_in_front,
	_distance_near_behind,
	_distance_above,
	_distance_below
};

enum
{
	k_dialogue_actor_team_2 = 2,
	k_dialogue_actor_team_3 = 3,
	k_dialogue_actor_team_7 = 7
};

#define k_player_weight_range 0.3f
#define k_minimum_player_weight 0.7f
#define k_reduced_player_bonus 0.5f
#define k_nearby_speaker_bonus 0.5f
#define k_random_word_max 65535.0f
#define k_one_unit_squared 1.0f
#define k_two_and_a_half_units_squared 6.25f
#define k_five_units_squared 25.0f
#define k_ten_units_squared 100.0f
#define k_vertical_separation 1.0f
#define k_line_spacing_seconds 0.2f
#define k_gesture_look_seconds 2.0f
#define k_repeat_speaker_weight 0.5f
#define k_object_type_match_bonus 2.0f
#define k_friendly_or_grouped_weight 0.6f
#define k_minimum_relative_weight 0.8f
#define k_parent_line_weight 0.8f
#define k_unspecified_detail_weight 0.8f
#define k_unspecified_actor_weight 0.6f
#define k_current_target_bonus 1.1f
#define k_speaker_radius 8.0f
#define k_speaker_radius_squared 64.0f
#define k_inverse_speaker_radius_squared 0.015625f
#define k_direction_test_radius_squared 9.0f
#define k_distance_match_bonus 1.5f

// Byte addressing keeps the original load order when the object is looked up again.
#define DIALOGUE_UNIT(index) (*(s_unit_record **)(g_object_headers->data + \
	((index) & 0xffff) * (int)sizeof(s_object_header_datum) + offsetof(s_object_header_datum, object)))

// The compiler needs byte addressing for the record being removed from a queue.
#define QUEUED_FIELD(record, type, name) (*(type *)((byte *)(record) + offsetof(s_vocalization_record, name)))

void machine_portals_apply_initial_flags(void);
void machine_portals_assign_references(void);

// Prepares the portals of a new BSP: opens all 512, gives the machines the portals they control, and closes
// those that start closed.
// @retail 0x210df0
void machine_portals_initialize_for_bsp(void)
{
	memset(g_machine_portal_open_bits, 0xff, sizeof(*g_machine_portal_open_bits));
	machine_portals_assign_references();
	machine_portals_apply_initial_flags();
}

// Moves a line that would start during an earlier one to 0.2 seconds after the end of that one, when their
// priorities and reply order require it. Lines that start within 2 ticks of each other count as simultaneous.
// A line below priority 11 waits out the scheduled duration of an overlapping line its own speaker has started.
// @retail 0x20f5a0
void vocalization_resolve_overlap(s_vocalization_record *current, s_vocalization_record const *previous)
{
	s_vocalization_table *table = vocalization_get_definitions();
	if (current->scheduled_time >= previous->scheduled_time &&
		current->scheduled_time < previous->scheduled_time + previous->duration)
	{
		bool close = abs(current->scheduled_time - previous->scheduled_time) < k_simultaneous_line_window_ticks;
		s_vocalization_definition *definition = &table->entries[current->type];
		// Before playback starts, a simultaneous reply can win a tie against a line with no parent.
		if ((previous->has_started && previous->object_index == current->object_index &&
			 current->priority < k_same_speaker_interrupt_priority) ||
			(definition->overlap_priority < previous->priority &&
			 (previous->has_started || current->priority <= previous->priority || !close) &&
			 (previous->has_started || current->priority != previous->priority || !close ||
			  current->parent == NONE || previous->parent != NONE)))
		{
			current->scheduled_time = previous->scheduled_time + previous->duration +
				real_to_long(g_game_time_globals->ticks_per_second * k_line_spacing_seconds);
		}
	}
}

struct s_vocalization_unit_flags
{
	byte unknown000[0x10a];
	word unused0 : 2;
	word body_depleted : 1;
	word unused1 : 13;
};

// Checks that dialogue is enabled, the line is still timely and the speaker is alive. If the speaker has an
// actor, it must be at least 3 seconds old and within the alert limit. For speakers with actors, some events
// also need a live target if specified. On rejection, has_pending_event reports whether a message still needs to reach listeners.
// @retail 0x20f960
long vocalization_can_play_queued_line(long index, s_vocalization_table *table, bool *has_pending_event)
{
	bool result = false;
	s_record_pool *records = g_vocalization_records;
	s_vocalization_record *record = &((s_vocalization_record *)records->data)[index & 0xffff];
	long time = g_game_time_globals->game_time;
	s_vocalization_definition *definition = &table->entries[record->type];
	if (has_pending_event)
		*has_pending_event = false;
	if (g_ai_shared_state->vocalizations_enabled && g_ai_shared_state->vocalization_silence_ticks <= 0)
	{
		real delay_ticks = g_game_time_globals->ticks_per_second * VOCALIZATION_FIELD(definition, real, allowed_delay);
		long ticks = real_to_long(delay_ticks);
		long start = record->requested_time;
		if (time - start <= ticks)
		{
			s_unit_record *object = UNIT_RECORD_AT(record->object_index);
			result = true;
			if (TEST_FIELD_BIT(((s_vocalization_unit_flags *)object)->body_depleted))
			{
				result = false;
			}
			else
			{
				long actor_index = object->actor_index;
				if (actor_index != NONE)
				{
					s_actor_view *actor = actor_get(actor_index);
					if (actor->alert_state > VOCALIZATION_FIELD(definition, short, maximum_alert_state) ||
						time - actor->creation_time < g_game_time_globals->ticks_per_second * k_minimum_speaker_age_seconds)
					{
						result = false;
					}
					else
					{
						short type = record->context.rule_group_index;
						// These events lose their meaning if the target has died.
						if (type >= 0 && type < k_dialogue_rule_group_limit && record->context.target_index != NONE)
						{
							switch (type)
							{
							case _dialogue_reached_cover:
							case 142:
							case _dialogue_ranged_attack:
							case 159:
							case _dialogue_allegiance_announcement:
							case _dialogue_alliance_intact:
							case 198:
								{
									s_vocalization_unit_flags *target = (s_vocalization_unit_flags *)object_try_get(record->context.target_index, NONE);
									if (!target || TEST_FIELD_BIT(target->body_depleted))
										result = false;
								}
								break;
							}
						}
					}
				}
			}
		}
	}
	else
	{
		result = false;
	}
	// The caller drops the line and its queued replies but can still deliver the event's message.
	if (!result && has_pending_event)
	{
		bool has_message = false;
		if (((s_vocalization_record *)g_vocalization_records->data)[index & 0xffff].context.listener_event.message_type)
			has_message = true;
		*has_pending_event = has_message;
	}
	return result;
}

// Returns 0.5 if the unit also speaks the last line in its side's queue that starts at or before the current
// tick plus the new line's start delay, otherwise 1, so that units take turns.
// @retail 0x20f1a0
real vocalization_get_repeat_weight(long object_index, short type)
{
	real result = 1.0f;
	s_vocalization_table *table = vocalization_get_definitions();
	if (table)
	{
		s_unit_record *object = UNIT_RECORD_AT(object_index);
		short team = object->team;
		short side = (short)ai_team_get_side(team);
		s_vocalization_queue *queue = &g_vocalization_queues[side];
		// Read the queue head before computing the delayed tick.
		long index = ((volatile s_vocalization_queue *)queue)->first;
		long time = game_time_get_delayed_tick((byte const *)g_game_time_globals, table->entries[type].start_delay);
		long found = NONE;
		for (; index != NONE; )
		{
			s_vocalization_record *node = vocalization_record_get(index);
			if (node->scheduled_time > time)
				break;
			found = index;
			index = node->next;
		}
		if (found != NONE && vocalization_record_get(found)->object_index == object_index)
			result = k_repeat_speaker_weight;
	}
	return result;
}

// Only the first AI properties entry participates in a dialogue type test.
PRIVATE __forceinline bool audio_object_type_matches(s_object_common_datum *object, long type)
{
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	return definition->ai_properties.count > 0 &&
		((s_object_ai_properties *)definition->ai_properties.address)->dialogue_kind_name == type;
}

// Tells whether an object is of the required type. A unit also matches through the vehicle it sits in and the
// weapon it holds. A match doubles the weight in scale.
// @retail 0x20c2f0
bool __stdcall vocalization_has_object_type(long object_index, long type, real *scale)
{
	bool result = false;
	if (object_index != NONE)
	{
		s_unit_record *object = DIALOGUE_UNIT(object_index);
		if (audio_object_type_matches(object, type))
			result = true;
		else if ((1 << object->object_type) & k_object_unit_mask)
		{
			if (object->parent_seat_index != NONE)
			{
				long parent = object->parent_index;
				if (((s_object_header_datum *)g_object_headers->data)[parent & 0xffff].type == _object_kind_vehicle)
				{
					long related = ai_resolve_vehicle_parent(parent);
					if (related != NONE)
					{
						byte *other = (byte *)OBJECT_DATUM_AT(related);
						if (audio_object_type_matches((s_object_common_datum *)other, type))
							result = true;
					}
				}
			}
			if (!result)
			{
				object = DIALOGUE_UNIT(object_index);
				long weapon = unit_inventory_weapon_index(object_index, object->current_weapon_index);
				if (weapon != NONE)
				{
					byte *other = (byte *)OBJECT_DATUM_AT(weapon);
					if (audio_object_type_matches((s_object_common_datum *)other, type))
						result = true;
				}
			}
		}
		if (result && scale)
			*scale *= k_object_type_match_bonus;
	}
	return result;
}

static inline void vocalization_add_weight(real *sum, real weight)
{
	*sum += weight;
}

// Picks a candidate at random by weight and returns its index, or -1 without candidates. Those below 80
// percent of the highest weight get weight 0 and cannot be chosen.
// An empty draw still advances the deterministic random seed.
// @retail 0x20f0a0
short vocalization_choose_weighted_candidate(s_vocalization_selection *entries, short count)
{
	short result = NONE;
	if (count == 1)
	{
		result = 0;
	}
	else
	{
		real maximum = 0.0f;
		real total = 0.0f;
		for (short i = 0; i < count; i++)
		{
			if (entries[i].weight > maximum)
				maximum = entries[i].weight;
		}
		for (short j = 0; j < count; j++)
		{
			if (entries[j].weight >= maximum * k_minimum_relative_weight)
				vocalization_add_weight(&total, entries[j].weight);
			else
				entries[j].weight = 0.0f;
		}
		real random = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
		real choice = total * random;
		real cumulative = 0.0f;
		for (short k = 0; k < count; k++)
		{
			if (entries[k].weight > 0.0f)
			{
				cumulative += entries[k].weight;
				if (cumulative >= choice)
				{
					result = k;
					break;
				}
			}
		}
	}
	return result;
}

s_record_pool *g_vocalization_records;

// Takes the marked lines out of the queue and frees their records. A speaker that still names a freed record
// forgets it.
// @retail 0x20fe20
void vocalization_queue_release_marked(s_vocalization_queue *owner)
{
	long *link = &owner->first;

	while (*link != NONE)
	{
		long node_index = *link;
		s_vocalization_record *node = vocalization_record_get(node_index);

		if (node->marked_for_release)
		{
			long next = node->next;

			s_vocalization_record &linked = *vocalization_record_get(*link);
			if (linked.object_index != NONE)
			{
				s_unit_record *object = UNIT_RECORD_AT(linked.object_index);
				s_unit_dialogue_state *object_link = (s_unit_dialogue_state *)((byte *)object + object->dialogue_offset);

				if (object_link->request.record_index == node_index)
				{
					object_link->request.record_index = NONE;
				}
			}

			record_pool_release(g_vocalization_records, node_index);
			*link = next;
			owner->count--;
		}
		else
		{
			link = &node->next;
		}
	}
}

// Lines following an insertion are spaced at least 0.2 seconds apart, in ticks.
PRIVATE inline long audio_queue_delay(void)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * k_line_spacing_seconds);
}

// Inserts a line by start time and delays later lines as needed. Rejects or drops lines that would start too
// late. A new reply on the same side must immediately follow its parent. If a player dies during a revert,
// the queue accepts only lines by or about that unit. Returns true on insertion. Frees marked lines even on failure.
// @retail 0x20f6a0
bool vocalization_queue_insert(s_vocalization_queue *owner, long node_index)
{
	bool result = false;
	s_vocalization_record *record = vocalization_record_get(node_index);
	long filter = owner->filter_object_index;
	if (filter == NONE || record->object_index == filter || record->context.target_index == filter)
	{
		// Find the insertion point after accounting for earlier lines.
		long previous = NONE;
		long next = NONE;
		for (long index = owner->first; index != NONE; )
		{
			s_vocalization_record *other = vocalization_record_get(index);
			vocalization_resolve_overlap(record, other);
			if (record->scheduled_time <= other->scheduled_time)
			{
				next = index;
				break;
			}
			previous = index;
			index = other->next;
		}

		// A reply on this side must still follow its parent after rescheduling.
		if (record->scheduled_time - record->requested_time <= record->allowed_delay_ticks &&
			(!record->reply_to_same_side || record->parent == NONE || record->parent == previous))
		{
			s_vocalization_record *before = previous == NONE ? NULL : vocalization_record_get(previous);
			if (before)
				before->next = node_index;
			else
				owner->first = node_index;
			record->next = next;
			owner->count++;

			// The first displaced line still uses its old predecessor for the reply check.
			if (next != NONE)
			{
				s_vocalization_record *last = vocalization_record_get(node_index);
				do
				{
					s_vocalization_record *other = vocalization_record_get(next);
					long delay = audio_queue_delay();
					long time = other->scheduled_time;
					if (time < last->scheduled_time + delay)
						time = last->scheduled_time + audio_queue_delay();
					other->scheduled_time = time;
					vocalization_resolve_overlap(other, last);
					if (!other->marked_for_release)
					{
						if (other->scheduled_time - other->requested_time > other->allowed_delay_ticks ||
							(other->reply_to_same_side && other->parent != NONE && other->parent != previous))
							vocalization_mark_chain_for_release(next);
						else
						{
							last = other;
							previous = next;
						}
					}
					next = other->next;
				} while (next != NONE);
			}
			result = true;
		}
	}
	vocalization_queue_release_marked(owner);
	return result;
}

enum
{
	k_path_object_sector_flag = 4,
	k_path_placed_object_limit = 2000,
	k_portal_starts_closed_flag = 8,
	k_bsp_specific_mapping_source = 0
};

struct s_path_sector_flags
{
	byte flags;
	byte unknown01[7];
};

// Each node moves the sectors from lower through upper, inclusive.
struct s_path_node_sector_range
{
	dword unknown00;
	long lower;
	long upper;
	short node_index;
	short unknown0e;
};

// The binding specifies how to permute the node coordinates into pathfinding space.
struct s_path_object_node
{
	short binding_index;
	byte vertical_axis;
	byte projection_side;
};

/* Each placed object lists its sectors from lower through upper and the nodes they move with. */
struct s_path_object_sectors
{
	dword has_node_bindings : 1;
	dword unknown : 31;
	long lower;
	long upper;
	long range_count;
	s_path_node_sector_range *ranges;
	long node_count;
	s_path_object_node *nodes;
};

struct s_pair_table
{
	long count;
	s_path_sector_flags *sectors;
	byte unknown08[0x28];
	long object_count;
	s_path_object_sectors *objects;
};

s_output_entry *g_path_node_bindings;

#if GAME_BUILD
/* The level numbers the nodes, and the console does not look whether the number has an entry. One without gets an entry
   that has no object. */
static s_output_entry *path_node_binding_at(short index)
{
	static s_output_entry nobody = { NONE };
	return index >= 0 && index < k_path_node_binding_count ? &g_path_node_bindings[index] : &nobody;
}
#endif

// Fills in the bindings of the nodes of a placed machine or scenery object. The result is always false.
// @retail 0x2101d0
bool path_bind_object_nodes(s_pair_table *table, long object_index)
{
	s_pathfinding_object *object = (s_pathfinding_object *)OBJECT_DATUM_AT(object_index);
	short pathfinding_index = NONE;

	if (object->type == _object_kind_scenery)
	{
		pathfinding_index = object->scenery_pathfinding_index;
	}
	else if (object->type == _object_kind_machine)
	{
		pathfinding_index = object->machine_pathfinding_index;
	}

	if (pathfinding_index >= 0)
	{
		if (pathfinding_index < table->object_count)
		{
			s_path_object_sectors *entry = &table->objects[pathfinding_index];

			if (TEST_FIELD_BIT(entry->has_node_bindings))
			{
				short i = 0;

				if (entry->node_count > 0)
				{
					do
					{
						s_path_object_node *node = &entry->nodes[i];
#if GAME_BUILD
						if (node->binding_index < 0 || node->binding_index >= k_path_node_binding_count)
						{
							port_game_note("this level has more than 100 moving parts to walk on: characters do not know the rest");
							i++;
							continue;
						}
#endif
						s_output_entry *output = &g_path_node_bindings[node->binding_index];

						output->node_index = i;
						output->object_index = object_index;
						output->vertical_axis = node->vertical_axis;
						output->projection_side = node->projection_side;
						i++;
					}
					while (i < entry->node_count);

					return false;
				}
			}
		}

		return false;
	}

	return false;
}

// Returns the index in g_path_node_bindings of an object's node, or -1 if the node has none. Unless bsp_key is
// NONE, its low byte selects the node.
// @retail 0x210310
short path_get_object_node_index(long object_index, long bsp_key)
{
	short result = NONE;
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->pathfinding_count > 0 && structure->pathfinding)
	{
		s_pair_table *table = (s_pair_table *)structure->pathfinding;
		s_pathfinding_object *object = (s_pathfinding_object *)OBJECT_DATUM_AT(object_index);
		short pathfinding_index = NONE;

		if (object->type == _object_kind_scenery)
		{
			pathfinding_index = object->scenery_pathfinding_index;
		}
		else if (object->type == _object_kind_machine)
		{
			pathfinding_index = object->machine_pathfinding_index;
		}

		if (pathfinding_index >= 0 && pathfinding_index < table->object_count)
		{
			s_path_object_sectors *entry = &table->objects[pathfinding_index];

			if (TEST_FIELD_BIT(entry->has_node_bindings) && bsp_key != NONE)
			{
				s_collision_model_lookup lookup;

				if (lookup.initialize(object_index))
				{
					short i = (short)(bsp_key & 0xff);

					if (i >= 0 && i < entry->node_count)
					{
						result = entry->nodes[i].binding_index;
					}
				}
			}
		}
	}

	return result;
}

// Returns the index in g_path_node_bindings of the object node that a sector moves with, or -1 for a sector
// that belongs to no object.
// @retail 0x2108a0
inline short path_get_sector_node_index(long sector_index)
{
	short result = NONE;
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->pathfinding_count > 0 && structure->pathfinding)
	{
		s_pair_table *table = (s_pair_table *)structure->pathfinding;

		if (sector_index >= 0 && sector_index < table->count)
		{
			if (table->sectors[sector_index].flags & k_path_object_sector_flag)
			{
				short i;

				for (i = 0; i < table->object_count; i++)
				{
					s_path_object_sectors *entry = &table->objects[i];

					if (TEST_FIELD_BIT(entry->has_node_bindings) &&
						sector_index >= entry->lower && sector_index <= entry->upper)
					{
						short j;

						for (j = 0; j < entry->range_count; j++)
						{
							s_path_node_sector_range *range = &entry->ranges[j];

							if (sector_index >= range->lower && sector_index <= range->upper)
							{
								short node_index = range->node_index;

								if (node_index >= 0 && node_index < entry->node_count)
								{
									result = entry->nodes[node_index].binding_index;
								}
								break;
							}
						}
						break;
					}
				}
			}
		}
	}

	return result;
}

enum
{
	k_node_axis_count = 3,
	k_projection_side_count = 2,
	k_node_projection_count = k_node_axis_count * k_projection_side_count
};

/* This table reverses the coordinate permutations in g_projection_axis_order_table. */
extern short const g_projection_inverse_axis_table[k_node_projection_count][k_node_axis_count] =
{
	{ 2, 1, 0 }, { 2, 0, 1 }, { 0, 2, 1 },
	{ 1, 2, 0 }, { 1, 0, 2 }, { 0, 1, 2 }
};

// Permute the node coordinates into pathfinding space.
// @retail 0x210d10
inline point3f *path_permute_node_axes(short vertical_axis, byte projection_side, real *in, point3f *out)
{
	long index = vertical_axis * (long)k_projection_side_count + projection_side;
	real z = in[g_projection_axis_order_table[index][2]];
	real y = in[g_projection_axis_order_table[index][1]];

	out->x = in[g_projection_axis_order_table[index][0]];
	out->y = y;
	out->z = z;
	return out;
}

// Puts coordinates of the pathfinding data back into the order of the object's node.
// @retail 0x210d60
inline point3f *path_restore_node_axes(short vertical_axis, byte projection_side, real *in, point3f *out)
{
	long index = vertical_axis * (long)k_projection_side_count + projection_side;
	real z = in[g_projection_inverse_axis_table[index][2]];
	real y = in[g_projection_inverse_axis_table[index][1]];

	out->x = in[g_projection_inverse_axis_table[index][0]];
	out->y = y;
	out->z = z;
	return out;
}

struct s_node_matrix_object
{
	byte unknown00[0x114];
	short nodes_size;
	short nodes_offset;
};

// Converts a point that is relative to an object node into the world. Without a node (index -1) the point is
// in the world already. If the object or node is missing, the point is copied and the result is false.
// @retail 0x2104b0
bool path_node_point_to_world(short output_index, point3f const *point, point3f *out)
{
	bool success = false;

	if (output_index != NONE)
	{
#if GAME_BUILD
		s_output_entry *output = path_node_binding_at(output_index);
#else
		s_output_entry *output = &g_path_node_bindings[output_index];
#endif

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_DATUM_AT(output->object_index);
			short node_index = output->node_index;

			if (node_index >= 0 && node_index < (long)(object->nodes_size / sizeof(transform4x3f)))
			{
				point3f local;

				path_restore_node_axes((char)output->vertical_axis, output->projection_side, (real *)point, &local);
				transform4x3f_apply_point((transform4x3f *)((byte *)object + object->nodes_offset) + node_index, &local, out);
				success = true;
			}
			else
			{
				*out = *point;
			}
		}
		else
		{
			*out = *point;
		}
	}
	else
	{
		*out = *point;
		success = true;
	}

	return success;
}

// Returns the world position of a path point, falling back to its stored coordinates.
// @retail 0x210850
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out)
{
	if (point->output_index != NONE)
	{
		if (!path_node_point_to_world(point->output_index, &point->point, out))
			*out = point->point;
	}
	else
	{
		*out = point->point;
	}

	return out;
}

// Closes the portals that the BSP marks to start closed.
// @retail 0x210e20
void machine_portals_apply_initial_flags(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	long i;

	for (i = 0; i < structure->portal_count; i++)
	{
		if (structure->portals[i].flags & k_portal_starts_closed_flag)
		{
			((dword *)g_machine_portal_open_bits)[i >> 5] &= ~(1 << (i & 0x1f));
		}
	}
}

struct s_machine_portal_view
{
	byte unknown00[0x1da];
	short first_portal_reference;
	short portal_reference_count;
};

// Clears the portal references on every machine without changing which portals are open.
// @retail 0x210e80
void machine_portals_clear_references(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_machine_flag, 0);

	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		s_machine_portal_view *object = (s_machine_portal_view *)OBJECT_DATUM_AT(state.iterator.object_index);

		object->first_portal_reference = NONE;
		object->portal_reference_count = 0;
	}
}

struct s_object_mapping_key
{
	long identifier;
	short origin_bsp_index;
	byte type;
	byte source;
};

/* Each placed machine controls a range of portal references. */
struct s_object_mapping_entry
{
	s_object_mapping_key key;
	short first_portal_reference;
	short portal_reference_count;
};

struct s_mapped_object_view
{
	byte unknown000[0xa4];
	s_object_mapping_key key;
	byte unknown0ac[0x1da - 0xac];
	short first_portal_reference;
	short portal_reference_count;
};

// Gives each machine the portals that the BSP lists for it. Identifier, type and source must match, and for
// source 0 the originating BSP must match too.
// @retail 0x210f00
void machine_portals_assign_references(void)
{
	machine_portals_clear_references();
	s_machine_portal_references *references = g_loaded_level_section->portal_references;
	for (long i = 0; i < references->machine_count; i++)
	{
		s_object_mapping_entry *entry = &references->machines[i];
		struct
		{
			s_object *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, k_object_machine_flag, 0);
		while ((state.object = object_advance_walk(&state.iterator)) != NULL)
		{
			s_mapped_object_view *object = (s_mapped_object_view *)OBJECT_DATUM_AT(state.iterator.object_index);
			s_object_mapping_key const *key = &object->key;
			bool matches = true;
			matches &= entry->key.type == key->type;
			matches &= entry->key.source == key->source;
			matches &= entry->key.identifier == key->identifier;
			if (matches)
			{
				if (entry->key.source == k_bsp_specific_mapping_source)
					matches &= entry->key.origin_bsp_index == key->origin_bsp_index;
				if (matches)
				{
					object->first_portal_reference = entry->first_portal_reference;
					object->portal_reference_count = entry->portal_reference_count;
					break;
				}
			}
		}
	}
}

enum
{
	k_wind_keep_direction_flag = 1,
	k_wind_apply_damping_flag = 2
};

#define k_wind_random_step 0.01f
#define k_wind_sample_step 0.125f
#define k_wind_samples_per_unit 8.0f
#define k_wind_rounding_bias 8388608.0f
#define k_wind_half_span 0.5f

/* The part of the wind tag that level_wind_update reads. The angles are in radians. */
struct s_wind_strength_settings
{
	real minimum_strength;
	real maximum_strength;
	real yaw_range;
	real vertical_angle_span;
};

void level_wind_sample_noise(vector3f *out, real const *position, real scale, real time);

/* These fields of the wind tag control noise and damping. */
struct s_wind_noise_settings
{
	real unknown00[4];
	real noise_scale;
	real noise_rate;
	real damping;
};

// Gets the wind of a source at a position: its direction mixed with noise. Bit 0 of flags keeps the direction
// at full strength under the noise, bit 1 applies the tag's damping. A source that is not active gives zero.
// @retail 0x211b70
void level_wind_sample_cell(short cell_index, real const *position, byte flags, vector3f *out)
{
	// Taking the address of the wind flags keeps them on the stack to match the original's code.
	byte const *flags_reference = &flags;
	byte mode = *flags_reference;
	if (cell_index >= 0 && cell_index < g_level_wind.cell_field.cell_count)
	{
		s_wind_cell *cell = &g_level_wind.cell_field.cells[cell_index];
		if (cell->active)
		{
			s_structure_bsp_tag *structure = g_loaded_level_section;
			s_wind_noise_settings *tag = (s_wind_noise_settings *)
				g_tag_instances[structure->weathers[cell_index].wind_tag_index & 0xffff].bytes;
			real noise_scale = 0.0f;
			if (!(mode & k_wind_keep_direction_flag))
				noise_scale = tag->noise_scale;
			vector3f noise;
			level_wind_sample_noise(&noise, position, tag->noise_scale * cell->interpolation, tag->noise_rate);
			out->i = cell->direction.i * (1.0f - noise_scale) + noise.i;
			out->j = cell->direction.j * (1.0f - noise_scale) + noise.j;
			out->k = cell->direction.k * (1.0f - noise_scale) + noise.k;
			if (mode & k_wind_apply_damping_flag)
			{
				out->i *= 1.0f - tag->damping;
				out->j *= 1.0f - tag->damping;
				out->k *= 1.0f - tag->damping;
			}
		}
		else
			*out = *g_real_math_zero_vector3d;
	}
	else
		*out = *g_real_math_zero_vector3d;
}

// Gets the wind at a position from the source that belongs to the cluster of its location. The result is
// always false.
// @retail 0x211b30
bool level_wind_sample_location(byte const *location, real const *position, byte flags, vector3f *out)
{
	short index = NONE;
	short cluster = ((s_location const *)location)->cluster_index;
	if (cluster != NONE)
	{
		s_level_cluster *clusters = g_loaded_level_section->clusters;
		index = (word)clusters[cluster].weather_index;
	}
	level_wind_sample_cell((short)index, position, flags, out);
	return false;
}

static inline real random_step(void)
{
	return random_index(&g_random_seeds->seed, 2) ? k_wind_random_step : -k_wind_random_step;
}

static inline real pin_real(real sample, real lower, real upper)
{
	return sample < lower ? lower : (sample > upper ? upper : sample);
}

// Advances the wind by one update: moves the noise on and lets the strength, yaw and pitch of each source
// wander by a small random step within the limits of its tag.
// @retail 0x2118c0
void level_wind_update(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	short i;

	g_level_wind.cell_field.tick++;

	// As in the original, a palette with more than k_wind_cell_limit entries runs past cells.
	for (i = 0; i < structure->weather_count; i++)
	{
		s_weather_palette_entry *source = &structure->weathers[i];
		s_wind_cell *cell = &g_level_wind.cell_field.cells[i];

		if (source->wind_tag_index != NONE)
		{
			s_wind_strength_settings *tag = (s_wind_strength_settings *)g_tag_instances[source->wind_tag_index & 0xffff].bytes;
			vector3f const &direction = source->wind_direction;
			vector2f angles;
			real scale;

			cell->strength_fraction += random_step();
			cell->strength_fraction = pin_real(cell->strength_fraction, 0.0f, 1.0f);

			cell->pitch_variation += random_step();
			cell->pitch_variation = pin_real(cell->pitch_variation, -1.0f, 1.0f);

			cell->yaw_variation += random_step();
			cell->yaw_variation = pin_real(cell->yaw_variation, -1.0f, 1.0f);

			cell->interpolation = (tag->maximum_strength - tag->minimum_strength) * cell->strength_fraction + tag->minimum_strength;

			vector3f_get_yaw_and_pitch(&angles, &direction);
			angles.j += tag->vertical_angle_span * cell->pitch_variation * k_wind_half_span;

			direction_from_angles(&cell->direction, angles.i + cell->yaw_variation * tag->yaw_range * k_wind_half_span, angles.j);

			scale = source->wind_scale * cell->interpolation;
			cell->direction.i *= scale;
			cell->direction.j *= scale;
			cell->direction.k *= scale;

			cell->active = true;
		}
		else
		{
			cell->active = false;
		}
	}

	g_level_wind.cell_field.cell_count = (short)structure->weather_count;
}

/* Each of three noise bands has eight rows of eight samples. Sample 0 is a random direction. Samples 1 to 7
   follow a cubic curve through the first samples of the previous, current and next two rows, wrapping
   within the band. */
// @retail 0x211cc0
void level_wind_initialize_noise(void)
{
	// Seed the first sample of each row, drawing one direction per band.
	dword *seed = &g_random_seeds->deterministic_seed;
	short row_index = 0;
	short sample;
	short band;

	do
	{
		band = 0;

		do
		{
			*seed = *seed * (long)k_random_multiplier + (long)k_random_increment;
			g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][0] =
				g_random_unit_vector_table[(short)(((*seed >> (long)k_random_result_shift) * k_random_unit_vector_count)
					>> (long)k_random_result_shift)];
			band++;
		}
		while (band < k_wind_band_count);

		row_index++;
	}
	while (row_index < k_wind_rows_per_band);

	// Fill each row from its neighbors, wrapping within the same band.
	row_index = 0;

	do
	{
		word previous_row = (word)((row_index - 1) & k_wind_row_mask);
		word next_row = (word)((row_index + 1) & k_wind_row_mask);
		word following_row = (word)((row_index + 2) & k_wind_row_mask);

		sample = 1;

		do
		{
			real t = (real)sample * k_wind_sample_step + (real)row_index;

			band = 0;

			do
			{
				real previous = (real)(row_index - 1);
				long band_start = band * k_wind_rows_per_band;
				long knot;
				// Reuse one stack slot for the three wrapped row indices.
				long &knot_row = knot;

				knot_row = following_row;
				knot_row += band_start;
				long row3 = knot_row;
				knot_row = next_row;
				knot_row += band_start;
				long row2 = knot_row;
				knot_row = previous_row;
				knot_row += band_start;

				vector3f *p3 = g_level_wind.cell_field.noise[row3];
				vector3f *p2 = g_level_wind.cell_field.noise[row2];
				vector3f *p1 = &g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][0];
				vector3f *p0 = g_level_wind.cell_field.noise[knot_row];
				vector3f *out = &g_level_wind.cell_field.noise[band * k_wind_rows_per_band + row_index][sample];
				real ta = t - (previous + 2.0f);
				real tb = t - (previous + 1.0f);
				real tc = t - previous;
				long i;

				for (i = 0; i < (long)(sizeof(out->n) / sizeof(out->n[0])); i++)
				{
					real third_difference = p3->n[i];
					real second_difference = p2->n[i];
					real first_difference = p1->n[i];
					real first_value = p0->n[i];

					/* Convert the four samples to forward differences. */
					third_difference -= second_difference;
					second_difference -= first_difference;
					first_difference -= first_value;
					third_difference -= second_difference;
					second_difference -= first_difference;
					third_difference -= second_difference;
					out->n[i] = ((third_difference * ta * (1.0f / 3.0f) + second_difference) * tb * 0.5f + first_difference) * tc + first_value;
				}

				band++;
			}
			while (band < k_wind_band_count);

			sample++;
		}
		while (sample < k_wind_samples_per_row);

		row_index++;
	}
	while (row_index < k_wind_rows_per_band);
}

/* Adds up one vector from each band of the noise table and scales the sum by a third of scale. The tick, the
   band's frequency, the noise rate and one coordinate of the position choose the vector. Adding 2 to the power of 23
   to the absolute value puts the low six bits of the rounded sample number in the index for that band. */
// @retail 0x211fd0
void level_wind_sample_noise(vector3f *out, real const *position, real scale, real noise_rate)
{
	real frequencies[k_wind_band_count] = { 0.1f, 0.2f, 0.07f };
	short i;

	*out = *g_real_math_zero_vector3d;
	scale *= 1.0f / 3.0f;

	for (i = 0; i < k_wind_band_count; i++)
	{
		real sample = ((real)g_level_wind.cell_field.tick * frequencies[i] * noise_rate + position[i]) * k_wind_samples_per_unit;
		short index;

		*(dword *)&sample &= 0x7fffffff;
		sample += k_wind_rounding_bias;
		index = *(dword *)&sample & k_wind_sample_mask;

		// Index all 64 samples of this band from the start of its first row.
		out->i += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].i;
		out->j += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].j;
		out->k += g_level_wind.cell_field.noise[i * k_wind_rows_per_band][index].k;
	}

	out->i *= scale;
	out->j *= scale;
	out->k *= scale;
}

// Evaluate a cubic through four equally spaced samples using forward differences.
// @retail 0x212100
void point3d_interpolate_cubic(point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real start, real step, real parameter)
{
	long i;

	for (i = 0; i < (long)(sizeof(out->n) / sizeof(out->n[0])); i++)
	{
		real x3 = p3->n[i];
		real x2 = p2->n[i];
		real x1 = p1->n[i];
		real x0 = p0->n[i];
		x3 -= x2;
		x2 -= x1;
		x1 -= x0;
		x3 -= x2;
		x2 -= x1;
		x3 -= x2;
		out->n[i] = ((x3 * (parameter - (step * 2.0f + start)) / (step * 3.0f) + x2) * (parameter - (start + step)) / (step * 2.0f) + x1) * (1.0f / step) * (parameter - start) + x0;
	}
}

// Returns the squared distance between two path points. They are changed to the world only if their nodes
// differ.
// @retail 0x210a30
real path_point_distance_squared(s_path_node_position const *first, s_path_node_position const *second)
{
	real distance_squared;

	if (first->output_index == second->output_index)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, &second->point, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		vector3f difference;
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return distance_squared;
}

// Returns the squared distance from a path point to a world position.
// @retail 0x210b60
inline real path_point_world_distance_squared(s_path_node_position const *first, point3f const *second)
{
	real distance_squared;

	if (first->output_index == NONE)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, second, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		point3f point;
		vector3f difference;

		path_point_get_world_position(first, &point);
		vector3d_from_points3d(&point, second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return distance_squared;
}

// Converts a vector that is relative to an object node into the world, as path_node_point_to_world does for a
// point.
// @retail 0x2105b0
bool path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out)
{
	bool success = false;

	if (output_index != NONE)
	{
#if GAME_BUILD
		s_output_entry *output = path_node_binding_at(output_index);
#else
		s_output_entry *output = &g_path_node_bindings[output_index];
#endif

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_DATUM_AT(output->object_index);
			short node_index = output->node_index;

			if (node_index >= 0 && node_index < (long)(object->nodes_size / sizeof(transform4x3f)))
			{
				vector3f local;

				path_restore_node_axes((char)output->vertical_axis, output->projection_side, (real *)vector, (point3f *)&local);
				matrix4x3_turn_and_scale_vector((transform4x3f *)((byte *)object + object->nodes_offset) + node_index, &local, out);
				success = true;
			}
			else
			{
				*out = *vector;
			}
		}
		else
		{
			*out = *vector;
		}
	}
	else
	{
		*out = *vector;
		success = true;
	}

	return success;
}

// The reverse of path_node_point_to_world: makes a point in the world relative to an object node.
// @retail 0x210690
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out)
{
	bool success = false;

	if (output_index != NONE)
	{
#if GAME_BUILD
		s_output_entry *output = path_node_binding_at(output_index);
#else
		s_output_entry *output = &g_path_node_bindings[output_index];
#endif

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_DATUM_AT(output->object_index);
			short node_index = output->node_index;

			if (node_index >= 0 && node_index < (long)(object->nodes_size / sizeof(transform4x3f)))
			{
				point3f local;

				matrix4x3_unapply_point((transform4x3f *)((byte *)object + object->nodes_offset) + node_index, point, &local);
				path_permute_node_axes((char)output->vertical_axis, output->projection_side, (real *)&local, out);
				success = true;
			}
			else
			{
				*out = *point;
			}
		}
		else
		{
			*out = *point;
		}
	}
	else
	{
		*out = *point;
		success = true;
	}

	return success;
}

// The reverse of path_node_vector_to_world: makes a vector in the world relative to an object node.
// @retail 0x210770
bool path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out)
{
	bool success = false;

	if (output_index != NONE)
	{
#if GAME_BUILD
		s_output_entry *output = path_node_binding_at(output_index);
#else
		s_output_entry *output = &g_path_node_bindings[output_index];
#endif

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_DATUM_AT(output->object_index);
			short node_index = output->node_index;

			if (node_index >= 0 && node_index < (long)(object->nodes_size / sizeof(transform4x3f)))
			{
				vector3f local;

				matrix4x3_unapply_vector((transform4x3f *)((byte *)object + object->nodes_offset) + node_index, vector, &local);
				path_permute_node_axes((char)output->vertical_axis, output->projection_side, (real *)&local, (point3f *)out);
				success = true;
			}
			else
			{
				*out = *vector;
			}
		}
		else
		{
			*out = *vector;
		}
	}
	else
	{
		*out = *vector;
		success = true;
	}

	return success;
}

// Returns the distance between two path points. They are changed to the world only if their nodes differ.
// @retail 0x210970
real path_point_distance(s_path_node_position const *first, s_path_node_position const *second)
{
	real distance_squared;

	if (first->output_index == second->output_index)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, &second->point, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		vector3f difference;
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return (real)sqrt(distance_squared);
}

// Returns the distance from a path point to a world position.
// @retail 0x210ac0
real path_point_world_distance(s_path_node_position const *first, point3f const *second)
{
	real distance_squared;

	if (first->output_index == NONE)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, second, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		point3f point;
		vector3f difference;
		path_point_get_world_position(first, &point);
		vector3d_from_points3d(&point, second, &difference);
		distance_squared = (difference.i * difference.i + difference.k * difference.k) + difference.j * difference.j;
	}

	return (real)sqrt(distance_squared);
}

// Gets the vector in the world from the first path point to the second.
// @retail 0x210be0
void path_point_vector_between(s_path_node_position const *first, s_path_node_position const *second, vector3f *out)
{
	if (first->output_index == second->output_index)
	{
		vector3d_from_points3d(&first->point, &second->point, out);
		if (first->output_index != NONE)
			path_node_vector_to_world(first->output_index, out, out);
	}
	else
	{
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, out);
	}
}

// Gets the vector in the world from a world position to a path point.
// @retail 0x210c90
void path_point_vector_from_world(point3f const *start, s_path_node_position const *end, vector3f *out)
{
	if (end->output_index == NONE)
	{
		vector3d_from_points3d(start, &end->point, out);
	}
	else
	{
		point3f point;

		path_point_get_world_position(end, &point);
		vector3d_from_points3d(start, &point, out);
	}
}

// Clears the node bindings and rebuilds them from the placed objects in the new BSP.
// @retail 0x210280
void path_rebuild_node_bindings(void)
{
	// As in the original, a larger combined placement count makes the loop below read past objects.
	long objects[k_path_placed_object_limit];
	long count = path_collect_placed_objects((s_path_object_counts *)g_scenario, objects, k_path_placed_object_limit);
#if GAME_BUILD /* The count is that of the level. The console's code reads on past the end of objects. */
	if (count > k_path_placed_object_limit)
	{
		port_game_note("this level has more than 2,000 placed objects: characters find no way over the rest");
		count = k_path_placed_object_limit;
	}
#endif
	s_pair_table *table = NULL;
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (structure->pathfinding_count > 0)
		table = (s_pair_table *)structure->pathfinding;
	for (long i = 0; i < k_path_node_binding_count; i++)
		g_path_node_bindings[i].object_index = NONE;
	if (table)
	{
		for (short i = 0; i < count; i++)
		{
			long object_index = objects[i];
			if (object_index != NONE)
				path_bind_object_nodes(table, object_index);
		}
	}
}

/* Returns the next player or NULL after the last. */
static __forceinline s_player_datum *vocalization_next_player(s_data_datum_iterator *iterator)
{
	s_record_pool *players = iterator->data;
	long index = record_pool_get_next_used_index(players, iterator->index + 1);
	s_player_datum *result;

	if (index != NONE)
	{
		result = (s_player_datum *)(players->data + players->size * index);
		iterator->index = index;
		iterator->datum_index = (result->identifier << 16) | index;
	}
	else
	{
		iterator->index = players->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	iterator->datum = (byte *)result;
	return result;
}

// Caches the best weight across player units on the actor. A player within 8 units gives 0.7 to 1, favoring
// nearby speakers in front of the player. A player prop with no visual detection reduces the bonus. More distant
// players give 0. The result is 1 without player units and 0 without a speaker actor.
// @retail 0x20e190
real vocalization_get_player_weight(long object_index)
{
	real result = 0.0f;
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	long actor_index = object->actor_index;
	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);
		// Other lines by this speaker share the cached result.
		if (actor->has_cached_player_weight)
			return actor->cached_player_weight;
		real maximum = 0.0f;
		bool found = false;
		s_data_datum_iterator iterator;
		iterator.data = g_player_records;
		iterator.datum_index = NONE;
		iterator.index = NONE;
		for (;;)
		{
			s_player_datum *player = vocalization_next_player(&iterator);
			if (!player)
				break;
			long unit_index = player->unit_index;
			if (unit_index != NONE)
			{
				real weight = 0.0f;
				found = true;
				point3f position;
				object_get_world_position(unit_index, &position);
				point3f *actor_position = &actor->position;
				real x = position.x - actor_position->x;
				real y = position.y - actor_position->y;
				real z = position.z - actor_position->z;
				real squared = z * z + y * y + x * x;
				if (squared > k_speaker_radius_squared)
					result = 0.0f;
				else
				{
					// A speaker behind the player or tracking them without visual detection earns a smaller bonus.
					vector3f forward = UNIT_RECORD_AT(unit_index)->aim_direction;
					vector3f direction;
					direction.i = actor_position->x - position.x;
					direction.j = actor_position->y - position.y;
					direction.k = actor_position->z - position.z;
					if (vector3f_normalize_get_length(&direction) > 0.0f)
					{
						weight = 1.0f - squared * k_inverse_speaker_radius_squared;
						real dot = forward.k * direction.k + forward.j * direction.j + forward.i * direction.i;
						if (dot < 0.0f)
						{
							weight = (pin_real(dot + 1.0f, 0.0f, 1.0f) + 1.0f) * weight * k_reduced_player_bonus;
						}
						long reference_index = actor_resolve_object_prop(unit_index, object->actor_index, false);
						if (reference_index != NONE && (signed char)prop_node_get(reference_index)->visual_detection_level < 1)
							weight *= k_reduced_player_bonus;
					}
					result = weight * k_player_weight_range + k_minimum_player_weight;
				}
			}
			if (result > maximum)
				maximum = result;
		}
		// Without a player unit to hear the line, its weight stays unchanged.
		if (!found)
			maximum = 1.0f;
		result = maximum;
		actor->cached_player_weight = result;
		actor->has_cached_player_weight = true;
	}
	return result;
}

// The line definition selects a slot in the table. Directed gestures can wait for a turn.
enum e_dialogue_gesture
{
	_gesture_none = 0,
	_gesture_directed_1 = 1,
	_gesture_immediate_2 = 2,
	_gesture_surprise_front = 3,
	_gesture_surprise_rear = 4,
	_gesture_directed_5 = 5,
	_gesture_directed_6 = 6,
	_gesture_directed_7 = 7,
	_gesture_immediate_8 = 8,
	_gesture_directed_9 = 9,
	_gesture_directed_10 = 10,
	_gesture_immediate_11 = 11,
	k_dialogue_gesture_count
};

extern long const g_vocalization_animation_table[k_dialogue_gesture_count] =
{
	_string_id_none, 0x0900077e, _animation_gesture_immediate_2,
	_animation_surprise_front, _animation_surprise_rear,
	_animation_gesture_directed_5, _animation_gesture_directed_6, _animation_gesture_directed_7,
	_animation_gesture_immediate_8, _animation_gesture_directed_9,
	_animation_gesture_directed_10, _animation_gesture_immediate_11
};

PRIVATE inline long audio_response_ticks(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Ask the speaker to look at the subject for the queued duration plus a second, or 1.5 seconds without a record.
// The line can pause the speaker and target separately. Directed gestures wait for the speaker to face
// the target, with a 2-second look request. Without a target the gesture is requested immediately.
// @retail 0x20d220
void vocalization_on_playback_start(long record_index, long object_index, short type, long const *context)
{
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	byte *other = NULL;
	s_actor_view *actor = NULL;
	s_vocalization_record *record = NULL;
	long target_index = ((s_vocalization_context const *)context)->target_index;
	if (target_index != NONE)
		other = (byte *)object_try_get(target_index, NONE);
	if (record_index != NONE)
		record = vocalization_record_get(record_index);
	long actor_index = object->actor_index;
	if (actor_index != NONE)
		actor = actor_get(actor_index);
	if (other && actor && target_index != object_index)
	{
		real seconds = k_dialogue_look_seconds;
		if (record)
			seconds = record->duration * g_game_time_globals->seconds_per_tick + k_dialogue_look_extra_seconds;
		if (actor->override_priority <= k_dialogue_look_priority)
		{
			actor->override_ticks = (short)audio_response_ticks(seconds);
			actor->override_direction_type = _dialogue_look_at_object;
			actor->override_target_index = ((s_vocalization_context const *)context)->target_index;
			actor->override_priority = k_dialogue_look_priority;
		}
	}
	if (type != NONE)
	{
		s_vocalization_table *table = vocalization_get_definitions();
		if (table)
		{
			s_vocalization_definition *definition = &table->entries[type];
			// The line can stop either participant for a different length of time.
			if (actor && VOCALIZATION_FIELD(definition, real, speaker_pause) > 0.0f)
				actor_extend_movement_pause(object->actor_index,
					(short)audio_response_ticks(VOCALIZATION_FIELD(definition, real, speaker_pause)));
			if (VOCALIZATION_FIELD(definition, real, target_pause) > 0.0f && other &&
				((1 << ((s_object_common_datum *)other)->object_type) & k_object_unit_mask) && ((s_unit_record *)other)->actor_index != NONE)
			{
				long delay = game_time_seconds_to_ticks(VOCALIZATION_FIELD(definition, real, target_pause));
				actor_extend_movement_pause(((s_unit_record *)other)->actor_index, (short)delay);
			}
			// A directed gesture takes precedence over the ordinary look request.
			if (actor && !unit_animation_blocks_new_action(object_index))
			{
				short gesture = VOCALIZATION_FIELD(definition, short, animation);
				if (gesture >= _gesture_none && gesture < k_dialogue_gesture_count)
				{
					switch (gesture)
					{
					case _gesture_directed_1:
					case _gesture_surprise_front:
					case _gesture_surprise_rear:
					case _gesture_directed_5:
					case _gesture_directed_6:
					case _gesture_directed_7:
					case _gesture_directed_9:
					case _gesture_directed_10:
						if (other)
						{
							if (actor->override_priority <= k_gesture_look_priority)
							{
								actor->override_ticks = (short)audio_response_ticks(k_gesture_look_seconds);
								actor->override_direction_type = _dialogue_look_at_object;
								actor->override_target_index = ((s_vocalization_context const *)context)->target_index;
								actor->override_priority = k_gesture_look_priority;
							}
							// Steering drops the gesture if it loses the look target before the turn.
							actor->pending_animation = g_vocalization_animation_table[VOCALIZATION_FIELD(definition, short, animation)];
							actor->requires_facing_alignment = true;
							break;
						}
						// Without a target, fall through and play the gesture now.
					case _gesture_immediate_2:
					case _gesture_immediate_8:
					case _gesture_immediate_11:
						actor_request_animation(object->actor_index, g_vocalization_animation_table[gesture], NULL);
						break;
					}
				}
			}
			// Hold fire for half the queued duration, including the pause, and allow the animation to finish after the audio.
			if (record && actor)
			{
				actor->fire_inhibit_ticks = record->duration / 2;
				short channel = VOCALIZATION_FIELD(definition, short, playing_channel);
				if (channel > 0)
					actor_blend_dialogue_animation(object->actor_index, channel - 1,
						g_game_time_globals->ticks_per_second + record->duration);
			}
		}
	}
}

PRIVATE __forceinline bool audio_target_is_known(s_unit_record *unit, long object_index)
{
	if (object_index != NONE)
	{
		long index = actor_find_known_prop(unit->actor_index, object_index);
		if (index != NONE)
		{
			s_prop_node_view *node = prop_node_get(index);
			if (node->state >= k_first_known_prop_state && node->state <= k_last_known_prop_state)
				return true;
		}
	}
	return false;
}

PRIVATE __forceinline bool audio_target_is_current(s_actor_view *actor, long object_index)
{
	if (object_index != NONE)
	{
		long index = actor->prop_ref_index;
		if (index != NONE)
			return prop_node_get(index)->object_index == object_index;
	}
	return false;
}

// Rates a nonplayer speaker for this rule. A reply cannot use the previous speaker's voice. If a sound is
// missing or on cooldown, each parent type retains 80 percent of the weight. A zero weight and NONE sound
// indicate failure even when the returned line type is valid. A positive minimum threat requires a speaker actor.
// @retail 0x20d8c0
short vocalization_evaluate_speaker(long source_index, s_vocalization_table *table, byte const *request,
	long object_index, long target_index, long previous_index, long *tag_index, real *weight)
{
	s_vocalization_rule const *rule = (s_vocalization_rule const *)request;
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	s_actor_view *actor = NULL;
	byte *source = NULL;
	short type = rule->type;
	bool eligible = true;
	real scale = 1.0f;
	long source_unit_index = NONE;
	bool found = false;
	real result_weight;
	long tag;
	byte *target = NULL;
	if (target_index != NONE)
		target = (byte *)OBJECT_DATUM_AT(target_index);
	if (source_index != NONE)
	{
		byte *candidate = (byte *)OBJECT_DATUM_AT(source_index);
		if ((1 << ((s_object_common_datum *)candidate)->object_type) & k_object_unit_mask)
		{
			source_unit_index = source_index;
			source = candidate;
		}
	}
	// An urgent line may play during pursuit or retreat.
	if (type >= 0 && type < table->count)
	{
		s_vocalization_definition *definition = &table->entries[type];
		short priority = VOCALIZATION_FIELD(definition, short, priority);
		long time = g_game_time_globals->game_time;
		short team = object->team;
		s_vocalization_queue *queue = &g_vocalization_queues[(short)ai_team_get_side(team)];
		long actor_index = object->actor_index;
		if (actor_index != NONE)
		{
			actor = actor_get(actor_index);
			if (actor && (actor->is_close_approach_enabled ||
				((actor->is_pursuing_aggressively || actor_behavior_find_level(actor_index, _behavior_retreat_group) != NONE) &&
				 priority < k_immediate_dialogue_priority)))
				eligible = false;
		}
		if ((bool)((object->state_flags >> k_unit_camouflage_active_bit) & 1))
			eligible = false;
		if ((object->object_type != _object_kind_biped || ((s_biped_record *)object)->biped_stun_ticks <= 0) && eligible &&
			(previous_index == NONE || unit_dialogue_get_name(object_index) !=
			 vocalization_record_get(previous_index)->dialogue_name))
		{
			if (actor)
			{
				// The rule must allow both the actor's alert state and its role on foot or in a vehicle.
				// A command script can still veto the line.
				dword mask = actor_behavior_get_state_mask(actor_index);
				if ((rule->behavior_mask & mask) != mask)
				{
					type = NONE;
					eligible = false;
				}
				else
				{
					long action = actor->first_command_script_index;
					if (action != NONE)
						eligible = command_script_get(action)->allows_vocalizations;
				}
			}
			if (eligible)
			{
				// Speakers always know themselves. Other participants may need a known prop.
				if ((rule->low_flags & k_rule_know_target) && object_index != target_index && actor &&
					!audio_target_is_known(object, target_index))
				{
					type = NONE;
					eligible = false;
				}
				else if ((rule->low_flags & k_rule_know_source) && object_index != source_unit_index && actor &&
					!audio_target_is_known(object, source_unit_index))
				{
					type = NONE;
					eligible = false;
				}
				else
				{
					bool require_friendly_or_grouped = (bool)((((dword)rule->signed_flags) >> k_rule_require_friendly_or_grouped_bit) & 1);
					bool friendly_or_grouped = false;
					if (!team_is_enemy(object->team, k_ai_player_team))
						friendly_or_grouped = true;
					else if (actor && actor->clump_index != NONE &&
						clump_get_by_index(actor->clump_index)->member_count > 1)
						friendly_or_grouped = true;
					if (require_friendly_or_grouped)
					{
						if (!friendly_or_grouped)
						{
							type = NONE;
							eligible = false;
						}
					}
					else if (friendly_or_grouped)
						scale = k_friendly_or_grouped_weight;
				}
			}
			if (eligible)
			{
				word flags = rule->flags;
				// Each flag requires the actor to be targeting that participant and rewards a match.
				if ((flags & k_rule_target_is_current) && actor)
				{
					if (!audio_target_is_current(actor, target_index))
					{
						type = NONE;
						eligible = false;
					}
					else
						scale *= k_current_target_bonus;
				}
				if (eligible && (flags & k_rule_source_is_current) && actor)
				{
					if (!audio_target_is_current(actor, source_unit_index))
					{
						type = NONE;
						eligible = false;
					}
					else
						scale *= k_current_target_bonus;
				}
				if (eligible && (flags & k_rule_enemy_requires_player_source) &&
					(!source || ((s_unit_record *)source)->controlling_player == NONE) &&
					team_is_enemy(object->team, k_ai_player_team))
					eligible = false;
			}
			if (eligible)
			{
				word flags = rule->flags;
				// Some lines belong to a search or a squad order to target the player.
				if (flags & k_rule_require_search)
				{
					if (actor)
					{
						if (actor_behavior_find_level(object->actor_index, k_dialogue_target_search) == NONE &&
							actor_behavior_find_level(object->actor_index, k_dialogue_joint_search) == NONE)
							eligible = false;
					}
					else
						eligible = false;
				}
				if (eligible && (flags & k_rule_require_player_order))
				{
					eligible = false;
					if (actor && actor->squad_index != NONE)
					{
						s_squad_datum *squad = squad_get(actor->squad_index);
						s_scenario_order *order = squad_get_order_definition((s_squad_order_view const *)squad);
						if (order)
							eligible = (bool)((order->flags >> k_target_player_order_bit) & 1);
					}
					else
						eligible = false;
				}
				// Allies can have different lines for each player representation.
				if (eligible && (flags & k_rule_check_source_representation))
				{
					eligible = false;
					if (source && ((s_unit_record *)source)->controlling_player != NONE)
					{
						if (object->team == k_ai_player_team)
							eligible = true;
						else if (!team_is_enemy(object->team, k_ai_player_team))
						{
							s_player_datum *player = &((s_player_datum *)g_player_records->data)[((s_unit_record *)source)->controlling_player & 0xffff];
							switch (object->team)
							{
							case k_dialogue_actor_team_2:
								eligible = player->settings.representation_byte == k_first_player_representation;
								break;
							case k_dialogue_actor_team_3:
							case k_dialogue_actor_team_7:
								eligible = player->settings.representation_byte == k_second_player_representation;
								break;
							default:
								eligible = false;
								break;
							}
						}
					}
				}
			}
			if (eligible)
			{
				// The minimum threat assumes an actor exists. The style can be optional.
				if (rule->minimum_threat > 0 &&
					ai_get_threat_threshold(rule->minimum_threat) > actor->smoothed_threat)
				{
					type = NONE;
					eligible = false;
				}
				else if (actor)
				{
					short current = actor_get_style_default_index(object->actor_index);
					short required = rule->style_default_index;
					if (required != current)
					{
						if (!required)
							scale *= k_unspecified_actor_weight;
						else
						{
							type = NONE;
							eligible = false;
						}
					}
				}
				else if (rule->style_default_index)
				{
					type = NONE;
					eligible = false;
				}
			}
			actor_index = object->actor_index;
			if (actor_index != NONE &&
				actor_get(actor_index)->alert_state > VOCALIZATION_FIELD(definition, short, maximum_alert_state))
				type = NONE;
			else if (eligible)
			{
				result_weight = vocalization_get_repeat_weight(object_index, type) * scale;
				if (object->controlling_player != NONE)
					type = NONE;
				else
				{
					// A player on either side of the exchange changes the chance of silence.
					real probability = VOCALIZATION_FIELD(definition, real, silence_probability);
					if ((target && ((s_unit_record *)target)->controlling_player != NONE) ||
						(source && ((s_unit_record *)source)->controlling_player != NONE))
						probability = VOCALIZATION_FIELD(definition, real, player_silence_probability);
					dword random = random_next(&g_random_seeds->deterministic_seed);
					if (!(probability > (real)random * (1.0f / k_random_word_max)))
					{
						// A missing sound or a cooldown sends the search to the parent line.
						while (type != NONE && definition)
						{
							tag = NONE;
							if (queue->cooldown_end_times[type] <= time && unit_dialogue_find_sound(object_index, type, &tag))
							{
								found = true;
								break;
							}
							type = VOCALIZATION_FIELD(definition, short, parent_type);
							result_weight *= k_parent_line_weight;
							if (type != NONE)
								definition = &table->entries[type];
						}
					}
				}
			}
		}
	}
	else
		type = NONE;
	if (!found)
	{
		*weight = 0.0f;
		*tag_index = NONE;
		return type;
	}
	*weight = result_weight;
	*tag_index = tag;
	return type;
}

// Searches a squad or group for the highest positive score and returns its unit or NONE. All six speaker
// searches return the line weight and vocalization_get_player_weight in weight and player_weight_out.
// Their product ranks speakers, with an extra proximity bonus in the nearby search.
// @retail 0x20e460
long vocalization_choose_group_speaker(long ai_index, s_vocalization_table *table, byte const *request,
	long previous_index, long *tag_index, short *type, real *weight, real *player_weight_out)
{
	real best = 0.0f;
	long chosen_tag = NONE;
	long chosen_type = NONE;
	long chosen = NONE;
	real chosen_weight = 0.0f;
	real chosen_player_weight = 0.0f;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor;
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long tag = NONE;
		real candidate_weight = 0.0f;
		if (actor->unit_index != NONE)
		{
			short candidate = vocalization_evaluate_speaker(NONE, table, request, actor->unit_index,
				NONE, previous_index, &tag, &candidate_weight);
			if (candidate != NONE && candidate_weight > 0.0f)
			{
				real player_weight = vocalization_get_player_weight(actor->unit_index);
				real score = player_weight * candidate_weight;
				if (score > best)
				{
					best = score;
					chosen_weight = candidate_weight;
					chosen_player_weight = player_weight;
					chosen = actor->unit_index;
					chosen_type = candidate;
					chosen_tag = tag;
				}
			}
		}
	}
	*tag_index = chosen_tag;
	*type = (short)chosen_type;
	*weight = chosen_weight;
	*player_weight_out = chosen_player_weight;
	return chosen;
}

// Gets the actor at index and moves the index to the next one of its clump. Returns false at the end.
static inline bool vocalization_next_clump_actor(long *index, s_actor_view **actor)
{
	if (*index == NONE)
		return false;
	*actor = actor_get(*index);
	*index = (*actor)->next_index;
	return true;
}

// Chooses the best speaker in the clump of the target's actor.
// @retail 0x20eeb0
long vocalization_choose_clump_speaker(s_vocalization_table *table, byte const *request, long target_index,
	long source_index, long previous_index, long *tag_index, short *type, real *weight, real *player_weight_out)
{
	long chosen = NONE;
	real best = 0.0f;
	real chosen_weight = 0.0f;
	real chosen_player_weight = 0.0f;
	short chosen_type = NONE;
	long chosen_tag = NONE;
	if (target_index != NONE)
	{
		s_unit_record *object = UNIT_RECORD_AT(target_index);
		long actor_index = object->actor_index;
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			long clump_index = actor->clump_index;
			if (clump_index != NONE)
			{
				// The target can compete with the rest of its clump.
				long index = clump_get_by_index(clump_index)->first_actor_index;
				while (vocalization_next_clump_actor(&index, &actor))
				{
					long unit_index = actor->unit_index;
					if (unit_index != NONE)
					{
						real candidate_weight;
						long tag;
						short candidate = vocalization_evaluate_speaker(source_index, table, request, unit_index,
							target_index, previous_index, &tag, &candidate_weight);
						if (candidate != NONE && candidate_weight > 0.0f)
						{
							// The score favors nearby speakers in front of a player.
							real player_weight = vocalization_get_player_weight(actor->unit_index);
							real score = player_weight * candidate_weight;
							if (score > best)
							{
								best = score;
								chosen_weight = candidate_weight;
								chosen_player_weight = player_weight;
								chosen_type = candidate;
								chosen_tag = tag;
								chosen = actor->unit_index;
							}
						}
					}
				}
			}
		}
	}
	*tag_index = chosen_tag;
	*type = (short)chosen_type;
	*weight = chosen_weight;
	*player_weight_out = chosen_player_weight;
	return chosen;
}

// Chooses the best speaker among active actors the group's first actor considers hostile.
// @retail 0x20e580
long vocalization_choose_enemy_speaker(long ai_index, s_vocalization_table *table, byte const *request,
	long previous_index, long *tag_index, short *type, real *weight, real *player_weight_out)
{
	real best = 0.0f;
	long chosen = NONE;
	long chosen_tag = NONE;
	long chosen_type = NONE;
	real chosen_weight = 0.0f;
	real chosen_player_weight = 0.0f;
	struct
	{
		s_actor_iterator actor_iterator;
		s_ai_actor_iterator group_iterator;
	} iterators;
	// The first actor's team determines who counts as an enemy.
	ai_actor_iterator_new(ai_index, &iterators.group_iterator);
	s_actor_datum *first = ai_actor_iterator_next(&iterators.group_iterator);
	if (first)
	{
		actor_iterator_initialize(&iterators.actor_iterator, true);
		short team = ((s_actor_view *)first)->team;
		s_actor_datum *actor;
		while ((actor = (s_actor_datum *)actor_iterator_advance(&iterators.actor_iterator)) != NULL)
		{
			short candidate_team = ((s_actor_view *)actor)->team;
			if (team == candidate_team || !game_is_team_hostile(team, candidate_team))
				continue;
			long tag = NONE;
			real candidate_weight = 0.0f;
			if (actor->unit_index != NONE)
			{
				// The speaker test leaves both event participants unspecified.
				short candidate = vocalization_evaluate_speaker(NONE, table, request, actor->unit_index,
					NONE, previous_index, &tag, &candidate_weight);
				if (candidate != NONE && candidate_weight > 0.0f)
				{
					real player_weight = vocalization_get_player_weight(actor->unit_index);
					real score = player_weight * candidate_weight;
					// The first enemy keeps the line on a tie.
					if (score > best)
					{
						best = score;
						chosen_weight = candidate_weight;
						chosen_player_weight = player_weight;
						chosen = actor->unit_index;
						chosen_type = candidate;
						chosen_tag = tag;
					}
				}
			}
		}
	}
	*tag_index = chosen_tag;
	*type = (short)chosen_type;
	*weight = chosen_weight;
	*player_weight_out = chosen_player_weight;
	return chosen;
}

// Chooses the best speaker among the AI units that sit in the target's vehicle and are not hostile to the
// target. Exclude both participants in the event.
// @retail 0x20ea60
long vocalization_choose_vehicle_speaker(s_vocalization_table *table, byte const *request, long target_index,
	long source_index, long previous_index, long *tag_index, short *type, real *weight, real *player_weight_out)
{
	s_unit_record *object = UNIT_RECORD_AT(target_index);
	long chosen = NONE;
	real best = 0.0f;
	real chosen_weight = 0.0f;
	real chosen_player_weight = 0.0f;
	short chosen_type = NONE;
	long chosen_tag = NONE;
	long parent = object->parent_index;
	if (parent != NONE && object->parent_seat_index != NONE &&
		((s_object_header_datum *)g_object_headers->data)[parent & 0xffff].type == _object_kind_vehicle)
	{
		s_object_seat seats[k_dialogue_seat_limit];
		// The compiler reuses the seat count's stack slot for the speaker weight.
		// Copy the seat count to remaining before the first candidate's weight overwrites it.
		union
		{
			long seat_count;
			real candidate_weight;
		} count_or_weight;
		// The search includes the outermost vehicle and its variant children.
		count_or_weight.seat_count = 0;
		unit_collect_seats(vehicle_get_outermost(parent), seats, (short *)&count_or_weight.seat_count, k_dialogue_seat_limit);
		if ((short)count_or_weight.seat_count > 0)
		{
			s_object_seat *seat = seats;
			long remaining = (word)count_or_weight.seat_count;
			// Only bystanders riding with the target can speak.
			do
			{
				long candidate_index = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
				if (candidate_index != target_index && candidate_index != source_index && candidate_index != NONE)
				{
					byte *candidate_object = (byte *)OBJECT_DATUM_AT(candidate_index);
					if (!game_is_team_hostile(((s_unit_record *)candidate_object)->team, object->team) &&
						((s_unit_record *)candidate_object)->actor_index != NONE)
					{
						long tag;

						short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
							target_index, previous_index, &tag, &count_or_weight.candidate_weight);
						if ((short)candidate != NONE && count_or_weight.candidate_weight > 0.0f)
						{
							// The player's position can tip the choice between riders.
							real player_weight = vocalization_get_player_weight(candidate_index);
							real score = player_weight * count_or_weight.candidate_weight;
							if (score > best)
							{
								best = score;
								chosen_weight = count_or_weight.candidate_weight;
								chosen_player_weight = player_weight;
								chosen_type = candidate;
								chosen_tag = tag;
								chosen = candidate_index;
							}
						}
					}
				}
				++seat;
			} while (--remaining);
		}
	}
	*tag_index = chosen_tag;
	*type = (short)chosen_type;
	*weight = chosen_weight;
	*player_weight_out = chosen_player_weight;
	return chosen;
}

// Chooses the best speaker among the other actors in the joint behavior that the target's actor takes part
// in. require_related limits them to actors of the type that leads the target's type.
// @retail 0x20ec80
long vocalization_choose_joint_speaker(long target_index, s_vocalization_table *table, byte const *request,
	long source_index, long previous_index, bool require_related, long *tag_index,
	short *type, real *weight, real *player_weight_out)
{
	long chosen = NONE;
	real best = 0.0f;
	real chosen_weight = 0.0f;
	real chosen_player_weight = 0.0f;
	short chosen_type = NONE;
	long chosen_tag = NONE;
	if (target_index != NONE)
	{
		s_unit_record *object = UNIT_RECORD_AT(target_index);
		long actor_index = object->actor_index;
		if (actor_index != NONE)
		{
			// The innermost joint behavior determines who can answer.
			s_slot_owner_entry *owner = (s_slot_owner_entry *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_slot_owner_entry));
			short slot = NONE;
			for (short i = owner->current; i >= 0; i--)
			{
				s_slot *candidate_slot = &owner->slots[i];
				if (candidate_slot->type != NONE)
				{
					s_slot_handler *handler = g_actor_behavior_handler_table[candidate_slot->type];
					if ((handler->kind == k_behavior_leaf_handler || handler->kind == k_behavior_group_handler) &&
						(byte)handler->is_joint_behavior)
					{
						slot = i;
						break;
					}
				}
			}
			if (slot != NONE)
			{
				long joint_index = ((s_joint_behavior_state *)&owner->slots[slot])->joint_index;
				// Only the leader and actors who accepted the invitation can answer.
				joint_state *joint = (joint_state *)joint_state_get(joint_index);
				for (long i = 0; i < k_maximum_joint_participants; i++)
				{
					joint_participant *entry = &joint->participants[i];
					long index = entry->actor_index;
					if (index != NONE && entry->status == _participant_accepted && index != object->actor_index &&
						(!require_related || actor_can_follow_type(object->actor_index, index)))
					{
						s_actor_view *candidate_actor = actor_get(index);
						long candidate_index = candidate_actor->unit_index;
						if (candidate_index != NONE)
						{
							long tag;
							real candidate_weight;
							short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
								target_index, previous_index, &tag, &candidate_weight);
							if (candidate != NONE && candidate_weight > 0.0f)
							{
								real player_weight = vocalization_get_player_weight(candidate_actor->unit_index);
								real score = player_weight * candidate_weight;
								if (score > best)
								{
									best = score;
									chosen_weight = candidate_weight;
									chosen_player_weight = player_weight;
									chosen_type = candidate;
									chosen_tag = tag;
									chosen = candidate_actor->unit_index;
								}
							}
						}
					}
				}
			}
		}
	}
	*tag_index = chosen_tag;
	*type = (short)chosen_type;
	*weight = chosen_weight;
	*player_weight_out = chosen_player_weight;
	return chosen;
}

// Searches hostile or nonhostile clumps for actors less than 8 units from the target, excluding both event
// participants. Proximity adds up to 50 percent for ranking only. If the target has an actor, require_related
// selects its leader type and same_type its own type. Without a target, search the group or its enemies.
// With neither target nor group, leave the outputs untouched.
// @retail 0x20e720
long vocalization_choose_nearby_speaker(bool nonenemy, long ai_index, s_vocalization_table *table, byte const *request,
	long target_index, long source_index, long previous_index, bool require_related, bool same_type,
	long *tag_index, short *type, real *weight, real *player_weight_out)
{
	long result = NONE;
	// Without a position, use the whole group or search among its enemies.
	if (target_index == NONE)
	{
		if (ai_index != NONE)
		{
			if (nonenemy)
				return vocalization_choose_group_speaker(ai_index, table, request, previous_index,
					tag_index, type, weight, player_weight_out);
			else
				return vocalization_choose_enemy_speaker(ai_index, table, request, previous_index,
					tag_index, type, weight, player_weight_out);
		}
	}
	else
	{
		long chosen = NONE;
		real best = 0.0f;
		real chosen_weight = 0.0f;
		real chosen_player_weight = 0.0f;
		short chosen_type = NONE;
		long chosen_tag = NONE;
		s_unit_record *object = UNIT_RECORD_AT(target_index);
		s_actor_view *actor = NULL;
		long actor_index = object->actor_index;
		if (actor_index != NONE)
			actor = actor_get(actor_index);
		point3f position;
		object_get_world_position(target_index, &position);
		s_actor_point_request iterator;
		actor_radius_iterator_initialize(&iterator, object->team, &position, !nonenemy, k_speaker_radius);
		s_actor_view *candidate_actor;
		while ((candidate_actor = (s_actor_view *)actor_find_next_nearby(&iterator)) != NULL)
		{
			long candidate_index = candidate_actor->unit_index;
			if (candidate_index == target_index || candidate_index == source_index || candidate_index == NONE)
				continue;
			if (actor)
			{
				// Apply the role restriction only when the target has an actor.
				bool related = true;
				if (require_related)
					related = actor_can_follow_type(object->actor_index, iterator.result_index);
				else if (same_type)
					related = actor->behavior_class == candidate_actor->behavior_class;
				if (!related)
					continue;
			}
			long tag;
			real candidate_weight;
			short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
				target_index, previous_index, &tag, &candidate_weight);
			if (candidate != NONE && candidate_weight > 0.0f)
			{
				real player_weight = vocalization_get_player_weight(candidate_actor->unit_index);
				real x = position.x - candidate_actor->position.x;
				real y = position.y - candidate_actor->position.y;
				real z = position.z - candidate_actor->position.z;
				// The proximity bonus affects the ranking here only.
				real score = player_weight * candidate_weight;
				real squared = (z * z + x * x) + y * y;
				if (squared < 0.0f)
					squared = 0.0f;
				else if (squared > k_speaker_radius_squared)
					squared = k_speaker_radius_squared;
				score *= (1.0f - squared * k_inverse_speaker_radius_squared) * k_nearby_speaker_bonus + 1.0f;
				if (score > best)
				{
					best = score;
					chosen_weight = candidate_weight;
					chosen_player_weight = player_weight;
					chosen = candidate_actor->unit_index;
					chosen_type = candidate;
					chosen_tag = tag;
				}
			}
		}
		*tag_index = chosen_tag;
		*type = chosen_type;
		*weight = chosen_weight;
		*player_weight_out = chosen_player_weight;
		result = chosen;
	}
	return result;
}

static inline real vocalization_distance_squared(point3f const *target, point3f const *source)
{
	vector3f difference;
	vector3d_from_points3d(target, source, &difference);
	return length_sq3f(&difference);
}

// Adds a candidate if a rule matches and a speaker scores above zero. General rules can lose weight when
// the event gives more detail. Cast request at each use to avoid an extra stack slot.
// @retail 0x20c440
void vocalization_evaluate_rule(s_vocalization_table *table, byte const *request, long target_index,
	long source_index, long previous_index, long ai_index, short team_relation, short target_type,
	short source_type, short event_detail, s_vocalization_selection *results, short *count)
{
	long chosen = NONE;
	short chosen_type = NONE;
	long tag = NONE;
	real base_weight = 0.0f;
	real scale = 1.0f;
	real weight = 0.0f;
	real player_weight = 0.0f;
	long source_unit = NONE;
	// Only a unit can speak as the event source.
	if (source_index != NONE &&
		((1 << ((s_object_header_datum *)g_object_headers->data)[source_index & 0xffff].type) & k_object_unit_mask))
		source_unit = source_index;
	bool eligible;
	s_vocalization_definition *definition;
	short line_type = ((s_vocalization_rule const *)request)->type;
	if (line_type < 0 || line_type >= table->count)
		eligible = false;
	else
	{
		definition = &table->entries[line_type];
		base_weight = VOCALIZATION_FIELD(definition, real, weight);
		eligible = true;
		// Prefer specific matches. The two actor types use one-based indices.
		short required = ((s_vocalization_rule const *)request)->relation;
		if (!required)
		{
			if (team_relation != _relation_no_teams && team_relation != NONE)
				scale = k_unspecified_detail_weight;
		}
		else if (required != team_relation)
			eligible = false;
		if (eligible)
		{
			required = ((s_vocalization_rule const *)request)->detail;
			if (!required)
			{
				if (event_detail != NONE && event_detail != 0)
					scale *= k_unspecified_detail_weight;
			}
			else if (event_detail != required)
				eligible = false;
		}
		if (eligible)
		{
			required = ((s_vocalization_rule const *)request)->target_actor_type - 1;
			short other_required = ((s_vocalization_rule const *)request)->source_actor_type - 1;
			if (target_type != NONE && required == NONE)
				scale *= k_unspecified_actor_weight;
			else if (target_type != required)
				eligible = false;
			if (eligible)
			{
				if (source_type != NONE && other_required == NONE)
					scale *= k_unspecified_actor_weight;
				else if (source_type != other_required)
					eligible = false;
			}
		}
		// Check the role of each object before testing its tag.
		if (eligible)
			eligible = vocalization_is_object_match(
				((s_vocalization_rule const *)request)->source_test, source_index, &scale);
	}
	if (eligible)
		eligible = vocalization_is_object_match(((s_vocalization_rule const *)request)->target_test, target_index, &scale);
	if (eligible && ((s_vocalization_rule const *)request)->source_object_type)
		eligible = vocalization_has_object_type(
			source_index, ((s_vocalization_rule const *)request)->source_object_type, &scale);
	if (eligible && ((s_vocalization_rule const *)request)->target_object_type)
		eligible = vocalization_has_object_type(target_index, ((s_vocalization_rule const *)request)->target_object_type, &scale);
	// A match on distance or direction gives the line extra weight.
	if (eligible && ((s_vocalization_rule const *)request)->distance_test)
	{
		eligible = false;
		if (target_index != NONE && source_index != NONE)
		{
			point3f target_position;
			point3f source_position;
			object_get_world_position(target_index, &target_position);
			object_get_world_position(source_index, &source_position);
			real squared = vocalization_distance_squared(&target_position, &source_position);
			// Direction is relative to the target. Height uses world coordinates.
			switch (((s_vocalization_rule const *)request)->distance_test)
			{
			case _distance_to_one:
				eligible = squared <= k_one_unit_squared;
				break;
			case _distance_one_to_two_and_a_half:
				eligible = squared <= k_two_and_a_half_units_squared && squared > k_one_unit_squared;
				break;
			case _distance_two_and_a_half_to_five:
				eligible = squared <= k_five_units_squared && squared > k_two_and_a_half_units_squared;
				break;
			case _distance_five_to_ten:
				eligible = squared <= k_ten_units_squared && squared > k_five_units_squared;
				break;
			case _distance_over_ten:
				eligible = squared > k_ten_units_squared;
				break;
			case _distance_near_in_front:
				if (squared < k_direction_test_radius_squared)
				{
					byte *object = (byte *)OBJECT_DATUM_AT(target_index);
					vector3f direction;
					vector3d_from_points3d(&target_position, &source_position, &direction);
					eligible = dot3f(&((s_object_common_datum *)object)->forward, &direction) > 0.0f;
				}
				break;
			case _distance_near_behind:
				if (squared < k_direction_test_radius_squared)
				{
					byte *object = (byte *)OBJECT_DATUM_AT(target_index);
					vector3f direction;
					vector3d_from_points3d(&target_position, &source_position, &direction);
					eligible = dot3f(&((s_object_common_datum *)object)->forward, &direction) < 0.0f;
				}
				break;
			case _distance_above:
				eligible = source_position.z - target_position.z > k_vertical_separation;
				break;
			case _distance_below:
				eligible = source_position.z - target_position.z < -k_vertical_separation;
				break;
			}
			if (eligible)
				scale *= k_distance_match_bonus;
		}
	}
	base_weight = scale * base_weight;
	if (eligible && base_weight > 0.0f && definition)
	{
		// The subject becomes the target of the chosen line.
		long response_target;
		switch (((s_vocalization_rule const *)request)->subject)
		{
		case _vocalization_subject_target:
			response_target = target_index;
			break;
		case _vocalization_subject_source:
			response_target = source_index;
			break;
		default:
			response_target = NONE;
			break;
		}
		// A bystander can speak about either participant.
		switch (((s_vocalization_rule const *)request)->speaker)
		{
		case _speaker_target:
			if (target_index != NONE)
			{
				chosen = target_index;
				chosen_type = vocalization_evaluate_speaker(source_index, table, request, target_index,
					target_index, previous_index, &tag, &weight);
				if (weight > 0.0f)
					player_weight = vocalization_get_player_weight(target_index);
			}
			break;
		case _speaker_source:
			if (source_unit != NONE)
			{
				chosen = source_unit;
				chosen_type = vocalization_evaluate_speaker(source_index, table, request, source_unit,
					target_index, previous_index, &tag, &weight);
				if (weight > 0.0f)
					player_weight = vocalization_get_player_weight(source_unit);
			}
			break;
		case _speaker_nearby_nonenemy:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index,
				source_index, previous_index, false, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_nearby_nonenemy_of_same_type:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index,
				source_index, previous_index, false, true, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_none:
			break;
		case _speaker_nearby_enemy:
			chosen = vocalization_choose_nearby_speaker(false, ai_index, table, request, target_index,
				source_index, previous_index, false, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_vehicle_occupant:
			if (target_index != NONE)
				chosen = vocalization_choose_vehicle_speaker(table, request, target_index, source_index, previous_index,
					&tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_joint_partner:
			if (target_index != NONE)
				chosen = vocalization_choose_joint_speaker(target_index, table, request, source_index, previous_index,
					false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_group:
			if (ai_index != NONE)
				chosen = vocalization_choose_group_speaker(ai_index, table, request, previous_index,
					&tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_nearby_leader:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index,
				source_index, previous_index, true, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_joint_leader_type:
			chosen = vocalization_choose_joint_speaker(target_index, table, request, source_index, previous_index,
				true, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_clump:
			chosen = vocalization_choose_clump_speaker(table, request, target_index, source_index, previous_index,
				&tag, &chosen_type, &weight, &player_weight);
			break;
		}
		// Combine the rule, speaker and player weights for the final draw.
		real final_weight = player_weight * weight * base_weight;
		if (chosen != NONE && final_weight > 0.0f)
		{
			results[*count].speaker_index = chosen;
			results[*count].target_index = response_target;
			results[*count].type = chosen_type;
			results[*count].sound_tag_index = tag;
			results[*count].weight = final_weight;
			++*count;
		}
	}
}

// Collects candidate lines and speakers from the event's rules until the list fills.
// In vocalization_request the requesting unit is the rule's target and the other object is its source.
// An invalid group clears the candidate count.
// @retail 0x20cbd0
void vocalization_collect_event_candidates(short group_index, s_vocalization_table *table, long target_index,
	long source_index, long previous_index, long ai_index, short event_detail,
	s_vocalization_selection *results, short maximum_count, short *count)
{
	long target_team = NONE;
	long source_team = NONE;
	long relation = _relation_unspecified;
	short source_type = NONE;
	short target_type = NONE;
	s_vocalization_table const *rule_table = table;
	if (group_index >= 0 && group_index < rule_table->group_count)
	{
		s_vocalization_rule_group *group = (s_vocalization_rule_group *)(table->groups +
			group_index * (int)(sizeof(s_vocalization_rule_group) / sizeof(short)));
		// The rules share each participant's team and behavior class.
		if (target_index != NONE)
		{
			byte *object = (byte *)OBJECT_DATUM_AT(target_index);
			target_team = ((s_unit_record *)object)->team;
			long actor_index = ((s_unit_record *)object)->actor_index;
			if (actor_index != NONE)
				target_type = actor_get(actor_index)->behavior_class;
		}
		if (source_index != NONE)
		{
			byte *object = (byte *)OBJECT_DATUM_AT(source_index);
			if ((1 << ((s_object_common_datum *)object)->object_type) & k_object_unit_mask)
			{
				source_team = ((s_unit_record *)object)->team;
				long actor_index = ((s_unit_record *)object)->actor_index;
				if (actor_index != NONE)
					source_type = actor_get(actor_index)->behavior_class;
			}
		}
		// Dialogue rules distinguish broken alliances from ordinary hostility.
		if (source_team == NONE && target_team == NONE)
			relation = _relation_no_teams;
		else if (source_team != NONE && source_team == target_team)
			relation = _relation_nonenemy;
		else if (game_allegiance_has_hostile_allies((short)target_team, (short)source_team))
			relation = _relation_hostile_allies;
		else if (!game_is_team_hostile((short)target_team, (short)source_team))
			relation = _relation_nonenemy;
		else if (game_is_team_hostile((short)target_team, (short)source_team))
			relation = _relation_hostile;
		// Each matching rule can nominate one speaker and line.
		short *rule_count = &group->count;
		if (*rule_count > 0)
		{
			for (short index = group->first_rule; index < group->first_rule + *rule_count; ++index)
			{
				if (*count >= maximum_count)
					break;
				vocalization_evaluate_rule(table, (byte *)&table->rules[index], target_index, source_index, previous_index,
					ai_index, (short)relation, target_type, source_type, event_detail, results, count);
			}
		}
	}
	else
		*count = 0;
}

// Removes a line from the queue because its unit stops saying it. If the listeners have not been told yet,
// any pending message is sent to them now and later replies in the same queue are removed as well.
// @retail 0x20fec0
void vocalization_on_dialogue_stop(long speaker_index, long record_index)
{
	if (record_index != NONE)
	{
		byte *speaker = (byte *)OBJECT_DATUM_AT(speaker_index);
		long team = ((s_unit_record *)speaker)->team;
		short side = (short)ai_team_get_side((short)team);
		long absolute_index = record_index & 0xffff;
		s_record_pool *pool = g_vocalization_records;
		__assume(pool != NULL);
		s_vocalization_queue *queue = (s_vocalization_queue *)((byte *)g_vocalization_queues + side * (int)sizeof(s_vocalization_queue));
		s_vocalization_record *record = (s_vocalization_record *)pool->data;
		__assume(record != NULL);
		record += absolute_index;
		if (!record->listeners_notified)
		{
			if (QUEUED_FIELD(record, long, context.listener_event.message_type))
				vocalization_notify_listeners(NONE, NONE, QUEUED_FIELD(record, long, object_index),
					(byte *)record + offsetof(s_vocalization_record, context));
			vocalization_mark_chain_for_release(record_index);
			vocalization_queue_release_marked(queue);
		}
		else
		{
			QUEUED_FIELD(record, byte, marked_for_release) = true;
			vocalization_queue_release_marked(queue);
		}
	}
}

// Tries lines on both sides once their scheduled tick has passed. Removes invalid lines with later replies
// in the same queue.
// Priority 12 must wait for listener notification before interrupting priority 10 or 11.
// The interruption test also allows ties at 13 and 14, though vocalization_submit_selection sends
// priorities 13 and above straight to the unit.
// @retail 0x20fb30
void vocalization_queues_update(void)
{
	s_vocalization_table *table = vocalization_get_definitions();
	long current_time = g_game_time_globals->game_time;
	for (short side = 0; side < k_ai_side_count; side++)
	{
		s_vocalization_queue *queue = (s_vocalization_queue *)((byte *)g_vocalization_queues + side * (int)sizeof(s_vocalization_queue));
		for (long node_index = queue->first; node_index != NONE; )
		{
			s_vocalization_record *record = vocalization_record_get(node_index);
			if (!record->marked_for_release)
			{
				// The queue is sorted. Later lines cannot start this tick either.
				if (record->scheduled_time >= current_time)
					break;
				if (!record->has_started)
				{
					s_vocalization_definition *definition = &table->entries[record->type];
					bool has_pending_event = false;
					if (vocalization_can_play_queued_line(node_index, table, &has_pending_event))
					{
						byte *speaker = (byte *)OBJECT_DATUM_AT(record->object_index);
						s_unit_dialogue_state *dialogue_state = (s_unit_dialogue_state *)(speaker + ((s_unit_record *)speaker)->dialogue_offset);
						short line_priority = record->priority;
						if (TEST_FIELD_BIT(((s_vocalization_unit_flags *)speaker)->body_depleted) && line_priority != k_dead_speaker_priority)
							goto next_record;
						short current_priority = dialogue_state->request.priority;
						// Check interruption rules before replacing an active line.
						if (current_priority)
						{
							bool can_interrupt;
							switch ((long)line_priority)
							{
							case k_wait_for_notification_priority:
								if (current_priority >= k_first_protected_line_priority && !dialogue_state->listeners_notified)
									goto next_record;
								can_interrupt = line_priority > current_priority;
								break;
							case k_immediate_dialogue_priority:
							case k_last_tie_interrupt_priority:
								can_interrupt = line_priority >= current_priority;
								break;
							default:
								can_interrupt = line_priority > current_priority;
								break;
							}
							if (!can_interrupt)
								goto next_record;
						}
						// Carry the queued delays and the event through to playback.
						s_unit_dialogue_request request;
						request.priority = definition->priority;
						request.entry_index = record->type;
						request.sound_tag_index = record->sound_tag_index;
						request.notification_delay_ticks = record->notification_delay_ticks;
						request.post_playback_delay_ticks = record->post_playback_delay_ticks;
						request.record_index = node_index;
						memcpy(&request.context, &record->context, sizeof(request.context));
						request.permutation_word = record->permutation_word;
						unit_dialogue_start(record->object_index, &request);
						record->has_started = true;
					}
					else
					{
						// A dropped line can still report an event to nearby actors.
						if (has_pending_event)
							vocalization_notify_listeners(NONE, NONE, record->object_index, (byte *)&record->context);
						vocalization_mark_chain_for_release(node_index);
					}
				}
			}
next_record:
			node_index = record->next;
		}
		vocalization_queue_release_marked(queue);
	}
}
