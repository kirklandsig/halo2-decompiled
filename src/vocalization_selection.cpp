// @flags /O2 /Ob1 /arch:SSE /Gr
/* Chooses who speaks which line of dialogue for an event, and runs the queues in which the lines of the player's
   side and of the other side wait for their turn.
   Each event has a group of rules in the dialogue tag. A rule names one line, the tests that the event and the
   speaker must pass, and who may speak it. Every rule that passes gives one candidate, a speaker with a line, and
   a weighted draw picks among the candidates.
   Start at vocalization_collect_event_candidates, which tries the rules of an event, and at
   vocalization_queues_update, which starts the waiting lines every tick. Both are near the end.
   vocalization_on_playback_start makes the speaker look at the subject and gesture. */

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
#include "real_math_types.h"
#include "data_array.h"
#include "game_time_delay.h"
#include "vector_magnitudes.h"
#include "slot_handler.h"
#include <string.h>
#include <stdlib.h>

#include "x87_round.h"
#include "record_pool.h"
#include "vocalization_queue.h"
#include "object_queries.h"
#include "ai.h"
#include "unit_weapon_queries.h"
#include "simulation_entity_create.h"
#include "actor_props.h"
#include "actor_path_following.h"
#include "actor_path_maneuvers.h"
#include "unit_animation_control.h"
#include "game_time_conversion.h"
#include "squad_management.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior.h"
#include "actor_behavior_choice.h"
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
#include "value_limits.h"

enum
{
	k_simultaneous_line_window_ticks = 3,
	k_minimum_speaker_age_seconds = 3,
	k_same_speaker_interrupt_priority = 11,
	k_gesture_look_priority = 1,
	k_dialogue_rule_group_limit = 200
};

// The flags of s_vocalization_rule. All but one are masks.
enum
{
	k_rule_know_target = 1, // the speaker's actor must know of the event's target
	k_rule_know_source = 2,
	k_rule_require_friendly_or_grouped_bit = 2, // Bit 2 (mask 4) requires a speaker who is not hostile to the
	                                          // player's team or has another actor in its clump.
	k_rule_target_is_current = 8, // the speaker's actor must be targeting the event's target
	k_rule_source_is_current = 0x10,
	k_rule_enemy_requires_player_source = 0x20, // an enemy speaks only if a player is the source
	k_rule_require_search = 0x40,
	k_rule_require_player_order = 0x80, // the squad's order must target the player
	k_rule_check_source_representation = 0x100 // the source must be a player whose appearance suits the speaker's team
};

// Bits and states of other records, which have names of their own in the headers given here.
enum
{
	k_unit_camouflage_active_bit = 3, // _unit_camouflage_active_bit in unit_player_and_surface_entities.h
	k_target_player_order_bit = 4, // the bit of k_order_target_player_flag in scenario_squads.h
	k_first_known_prop_state = 1, // _prop_perceived in props.h
	k_last_known_prop_state = 2 // _prop_just_lost in props.h
};

// How the teams of the event's target and source stand to each other, as a rule can require it. Zero in a rule
// accepts any relation.
enum
{
	_relation_unspecified = 2, // the start value, which every pair of teams replaces
	_relation_nonenemy = 3,
	_relation_hostile = 4,
	_relation_hostile_allies = 5 // allies who have turned hostile
};

// Where a rule can require the event's source to be, as seen from the target. The first five are ranges of
// distance in world units. Near is within 3 units, above and below mean by more than 1 unit.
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

// Gives the record of a unit, as UNIT_RECORD_AT does. Byte addressing keeps the original load order when the
// object is looked up again.
#define DIALOGUE_UNIT(index) (*(s_unit_record **)(g_object_headers->data + \
	((index) & k_object_pool_index_mask) * (int)sizeof(s_object_header_datum) + offsetof(s_object_header_datum, object)))

// Gives a field of the record being removed from a queue. The byte addressing matches the original's code.
#define QUEUED_FIELD(record, type, name) (*(type *)((byte *)(record) + offsetof(s_vocalization_record, name)))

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
		s_vocalization_definition *definition = &table->entries[current->line_type];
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

// Returns true if a queued line may still be spoken. Dialogue must be enabled, the line not too late and the speaker
// alive. A speaker with an actor must also be at least 3 seconds old and within the line's alert limit, and for some
// events the target must be alive if the line names one. After a refusal has_pending_event, if supplied, tells
// whether the line's message still needs to reach listeners.
// @retail 0x20f960
long vocalization_can_play_queued_line(long index, s_vocalization_table *table, bool *has_pending_event)
{
	bool result = false;
	s_record_pool *records = g_vocalization_records;
	s_vocalization_record *record = &((s_vocalization_record *)records->data)[index & k_record_pool_index_mask];
	long time = g_game_time_globals->game_time;
	s_vocalization_definition *definition = &table->entries[record->line_type];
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
			if (TEST_FIELD_BIT(object->body_depleted))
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
						short event_type = record->context.rule_group_index;
						// These events lose their meaning if the target has died. No code requests 142, 159 or 198 by
						// name. A level's orders and the replies in the dialogue tag can ask for any event by number.
						if (event_type >= 0 && event_type < k_dialogue_rule_group_limit && record->context.target_index != NONE)
						{
							switch (event_type)
							{
							case _dialogue_reached_cover:
							case 142:
							case _dialogue_ranged_attack:
							case 159:
							case _dialogue_allegiance_change:
							case _dialogue_alliance_at_peace:
							case 198:
								{
									s_object_common_datum *target =
										(s_object_common_datum *)object_try_get(record->context.target_index, NONE);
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
		if (((s_vocalization_record *)g_vocalization_records->data)[index & k_record_pool_index_mask]
				.context.listener_event.message_type)
			has_message = true;
		*has_pending_event = has_message;
	}
	return result;
}

// Returns 0.5 if the unit also speaks the last line in its side's queue that starts at or before the current
// tick plus the new line's start delay, otherwise 1, so that units take turns.
// @retail 0x20f1a0
real vocalization_get_repeat_weight(long object_index, short line_type)
{
	real result = 1.0f;
	s_vocalization_table *table = vocalization_get_definitions();
	if (table)
	{
		s_unit_record *object = UNIT_RECORD_AT(object_index);
		short team = object->team;
		short side = (short)ai_team_get_side(team);
		s_vocalization_queue *queue = &g_vocalization_queues[side];
		// Volatile keeps the read of the queue head before the delayed tick is computed.
		long index = ((volatile s_vocalization_queue *)queue)->first;
		long time = game_time_get_delayed_tick(g_game_time_globals, table->entries[line_type].start_delay);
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

// Returns true if the object's tag gives it this name as the kind of thing that dialogue calls it.
// The name is in the tag's first AI properties entry. An object without an entry does not match.
PRIVATE __forceinline bool dialogue_object_kind_matches(s_object_common_datum *object, long kind_name)
{
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	return definition->ai_properties.count > 0 &&
		((s_object_ai_properties *)definition->ai_properties.address)->dialogue_kind_name == kind_name;
}

// Tells whether an object is of the kind that a rule names. A unit also matches through the vehicle it sits in and
// the weapon it holds. A match doubles the weight in scale, if supplied.
// @retail 0x20c2f0
bool __stdcall vocalization_has_object_type(long object_index, long kind_name, real *scale)
{
	bool result = false;
	if (object_index != NONE)
	{
		s_unit_record *object = DIALOGUE_UNIT(object_index);
		if (dialogue_object_kind_matches(object, kind_name))
			result = true;
		else if ((1 << object->object_type) & k_object_unit_mask)
		{
			if (object->parent_seat_index != NONE)
			{
				long parent = object->parent_index;
				if (((s_object_header_datum *)g_object_headers->data)[parent & k_object_pool_index_mask].type == _object_kind_vehicle)
				{
					long related = ai_resolve_vehicle_parent(parent);
					if (related != NONE)
					{
						s_object_common_datum *other = OBJECT_DATUM_AT(related);
						if (dialogue_object_kind_matches(other, kind_name))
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
					s_object_common_datum *other = OBJECT_DATUM_AT(weapon);
					if (dialogue_object_kind_matches(other, kind_name))
						result = true;
				}
			}
		}
		if (result && scale)
			*scale *= k_object_type_match_bonus;
	}
	return result;
}

// Adds one weight to a sum.
static inline void vocalization_add_weight(real *sum, real weight)
{
	*sum += weight;
}

// Returns the chosen candidate's index, or NONE if no candidate wins.
// A lone candidate wins regardless of weight. Otherwise the draw sets weights below 80 percent
// of the highest weight to zero and picks at random among the positive weights.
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

// The records of all queued lines, which both sides share. vocalization_queues_initialize allocates it.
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

// Returns the minimum gap in ticks between a displaced line's start and the preceding line's start.
// The gap is 0.2 seconds.
PRIVATE inline long vocalization_queue_spacing_ticks(void)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * k_line_spacing_seconds);
}

// Returns true if it inserts the line in order of start time. It delays later lines as needed.
// It rejects or drops lines that would start too late. A new reply on the same side must immediately
// follow its parent. If a player dies during a revert, the queue accepts only lines by or about that unit.
// It frees marked lines even on failure.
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

			// Check replies against the line before the insertion point until a displaced line survives.
			// Each surviving line then becomes the predecessor for the next check.
			if (next != NONE)
			{
				s_vocalization_record *last = vocalization_record_get(node_index);
				do
				{
					s_vocalization_record *other = vocalization_record_get(next);
					long delay = vocalization_queue_spacing_ticks();
					long time = other->scheduled_time;
					if (time < last->scheduled_time + delay)
						time = last->scheduled_time + vocalization_queue_spacing_ticks();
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

// Returns the best weight across player units and caches it on the speaker's actor.
// A player within 8 units gives 0.7 to 1, favoring nearby speakers in front of the player.
// Nearby teammates form a group called a clump. They share a record called a prop for each known object.
// If the speaker tracks the player through a prop without seeing the player, the bonus is smaller.
// More distant players give 0. The result is 1 without player units and 0 without a speaker actor.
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

// A line's animation field selects one of these gestures and its entry in g_vocalization_animation_table.
// A directed gesture waits for the speaker to face the active look direction. A higher-priority look
// can keep the speaker from turning toward the line's target. Without a target, the speaker requests
// the gesture at once, as it does for an immediate gesture.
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
	_string_id_none, _animation_gesture_directed_1, _animation_gesture_immediate_2,
	_animation_surprise_front, _animation_surprise_rear,
	_animation_gesture_directed_5, _animation_gesture_directed_6, _animation_gesture_directed_7,
	_animation_gesture_immediate_8, _animation_gesture_directed_9,
	_animation_gesture_directed_10, _animation_gesture_immediate_11
};

// Converts seconds to game ticks for the looks and pauses below. game_time_seconds_to_ticks does the same.
PRIVATE inline long vocalization_response_ticks(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Makes the speaker look at the line's target, pause and gesture as the line starts.
// The look lasts for the queued duration plus a second, or 1.5 seconds without a record.
// The line can pause the speaker and target separately. A directed gesture requests a 2-second look
// at the target unless a higher-priority look is in force. The gesture waits for the speaker to face
// the active look direction. Without a target the gesture is requested immediately.
// @retail 0x20d220
void vocalization_on_playback_start(long record_index, long object_index, short line_type,
	s_vocalization_context const *context)
{
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	// The target can be any object. Its actor is read only after the test for a unit.
	s_unit_record *other = NULL;
	s_actor_view *actor = NULL;
	s_vocalization_record *record = NULL;
	long target_index = context->target_index;
	if (target_index != NONE)
		other = (s_unit_record *)object_try_get(target_index, NONE);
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
			actor->override_ticks = (short)vocalization_response_ticks(seconds);
			actor->override_direction_type = _dialogue_look_at_object;
			actor->override_target_index = context->target_index;
			actor->override_priority = k_dialogue_look_priority;
		}
	}
	if (line_type != NONE)
	{
		s_vocalization_table *table = vocalization_get_definitions();
		if (table)
		{
			s_vocalization_definition *definition = &table->entries[line_type];
			// The line can stop either participant for a different length of time.
			if (actor && VOCALIZATION_FIELD(definition, real, speaker_pause) > 0.0f)
				actor_extend_movement_pause(object->actor_index,
					(short)vocalization_response_ticks(VOCALIZATION_FIELD(definition, real, speaker_pause)));
			if (VOCALIZATION_FIELD(definition, real, target_pause) > 0.0f && other &&
				((1 << other->object_type) & k_object_unit_mask) && other->actor_index != NONE)
			{
				long delay = game_time_seconds_to_ticks(VOCALIZATION_FIELD(definition, real, target_pause));
				actor_extend_movement_pause(other->actor_index, (short)delay);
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
								actor->override_ticks = (short)vocalization_response_ticks(k_gesture_look_seconds);
								actor->override_direction_type = _dialogue_look_at_object;
								actor->override_target_index = context->target_index;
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

// Tells whether the unit's actor perceives the object or has only just lost it. A prop is an actor's record of an
// object that it knows of.
PRIVATE __forceinline bool vocalization_speaker_knows_object(s_unit_record *unit, long object_index)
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

// Tells whether the object is the one that the actor targets now.
PRIVATE __forceinline bool vocalization_speaker_targets_object(s_actor_view *actor, long object_index)
{
	if (object_index != NONE)
	{
		long index = actor->prop_ref_index;
		if (index != NONE)
			return prop_node_get(index)->object_index == object_index;
	}
	return false;
}

// Tests whether a unit may speak the line of a rule and returns the type of the line it would speak, with that
// line's sound in tag_index and the weight of the choice in weight. A weight of zero and a sound of NONE mean
// that it may not, whatever the returned type.
// A unit that a player controls never speaks here. A reply cannot use the previous speaker's voice. If the sound
// is missing or the line is on cooldown, the search goes on to the parent types, less specific lines, and each step
// retains 80 percent of the weight. A positive minimum threat requires a speaker actor.
// @retail 0x20d8c0
short vocalization_evaluate_speaker(long source_index, s_vocalization_table *table, s_vocalization_rule const *event_rule,
	long object_index, long target_index, long previous_index, long *tag_index, real *weight)
{
	// The rule is read through a copy of its pointer to match the original's code. For the same reason the target
	// and the source are kept as byte pointers and read as units where their player is asked for.
	s_vocalization_rule const *rule = event_rule;
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	s_actor_view *actor = NULL;
	byte *source = NULL;
	short type = rule->line_type;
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
	// An actor that closes in, pursues or retreats keeps silent, but an urgent line may play in the last two cases.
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
					!vocalization_speaker_knows_object(object, target_index))
				{
					type = NONE;
					eligible = false;
				}
				else if ((rule->low_flags & k_rule_know_source) && object_index != source_unit_index && actor &&
					!vocalization_speaker_knows_object(object, source_unit_index))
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
					if (!vocalization_speaker_targets_object(actor, target_index))
					{
						type = NONE;
						eligible = false;
					}
					else
						scale *= k_current_target_bonus;
				}
				if (eligible && (flags & k_rule_source_is_current) && actor)
				{
					if (!vocalization_speaker_targets_object(actor, source_unit_index))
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
						if (actor_behavior_find_level(object->actor_index, _behavior_target_search) == NONE &&
							actor_behavior_find_level(object->actor_index, _behavior_joint_search) == NONE)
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
				// Some lines are for one of the two characters a player can appear as. Human allies speak them to a
				// player with the first representation, Covenant and Prophet allies to one with the second. The
				// player's own team speaks them to both and every other team to neither.
				if (eligible && (flags & k_rule_check_source_representation))
				{
					eligible = false;
					if (source && ((s_unit_record *)source)->controlling_player != NONE)
					{
						if (object->team == k_ai_player_team)
							eligible = true;
						else if (!team_is_enemy(object->team, k_ai_player_team))
						{
							s_player_datum *player = &((s_player_datum *)g_player_records->data)
								[((s_unit_record *)source)->controlling_player & k_record_pool_index_mask];
							switch (object->team)
							{
							case k_ai_human_team:
								eligible = player->settings.representation_byte == k_first_player_representation;
								break;
							case k_ai_covenant_team:
							case k_ai_prophet_team:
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

// Returns the unit with the highest positive score in a squad or group, or NONE.
// This search and the five below it each pick one speaker for a rule. A unit's score is the weight of its line times
// its player weight (vocalization_get_player_weight), and the first unit wins a tie. The nearby search alone adds a
// bonus for proximity to the score. The searches give back the two weights apart, without that bonus, in weight and
// player_weight_out. For the later draw between lines, vocalization_evaluate_rule starts with the weight
// from the line definition, adjusts it for the rule's tests and multiplies it by both speaker weights.
// tag_index and type receive the chosen line's sound and type.
// @retail 0x20e460
long vocalization_choose_group_speaker(long ai_index, s_vocalization_table *table, s_vocalization_rule const *rule,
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
			short candidate = vocalization_evaluate_speaker(NONE, table, rule, actor->unit_index,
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

// Returns true if it supplies the actor at *index and advances *index to the next actor in the clump.
// It returns false if *index is already NONE.
static inline bool vocalization_next_clump_actor(long *index, s_actor_view **actor)
{
	if (*index == NONE)
		return false;
	*actor = actor_get(*index);
	*index = (*actor)->next_clump_actor_index;
	return true;
}

// Chooses the best speaker in the clump of the target's actor, the group of nearby actors on its team.
// @retail 0x20eeb0
long vocalization_choose_clump_speaker(s_vocalization_table *table, s_vocalization_rule const *rule, long target_index,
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
						short candidate = vocalization_evaluate_speaker(source_index, table, rule, unit_index,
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
long vocalization_choose_enemy_speaker(long ai_index, s_vocalization_table *table, s_vocalization_rule const *rule,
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
				short candidate = vocalization_evaluate_speaker(NONE, table, rule, actor->unit_index,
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
// target. The event's target and source themselves do not count.
// @retail 0x20ea60
long vocalization_choose_vehicle_speaker(s_vocalization_table *table, s_vocalization_rule const *rule, long target_index,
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
		((s_object_header_datum *)g_object_headers->data)[parent & k_object_pool_index_mask].type == _object_kind_vehicle)
	{
		s_object_seat seats[k_dialogue_seat_limit];
		// The compiler reuses the seat count's stack slot for the speaker weight.
		// Copy the seat count to remaining before the first candidate's weight overwrites it.
		union
		{
			long seat_count;
			real candidate_weight;
		} count_or_weight;
		// Search the outermost vehicle and its variant children, the units its model variant attaches to it.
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
					s_unit_record *candidate_object = UNIT_RECORD_AT(candidate_index);
					if (!game_is_team_hostile(candidate_object->team, object->team) &&
						candidate_object->actor_index != NONE)
					{
						long tag;

						short candidate = vocalization_evaluate_speaker(source_index, table, rule, candidate_index,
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

// Chooses the best speaker among the other actors who share the target's joint behavior, such as a joint search.
// When require_related is true, only actors whose behavior class leads the target's class can speak.
// @retail 0x20ec80
long vocalization_choose_joint_speaker(long target_index, s_vocalization_table *table, s_vocalization_rule const *rule,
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
			s_slot_owner_entry *owner = (s_slot_owner_entry *)(g_actors->data +
				(actor_index & k_record_pool_index_mask) * sizeof(s_slot_owner_entry));
			short slot = NONE;
			for (short i = owner->current; i >= 0; i--)
			{
				s_slot *candidate_slot = &owner->slots[i];
				if (candidate_slot->type != NONE)
				{
					s_slot_handler *handler = g_actor_behavior_handler_table[candidate_slot->type];
					if ((handler->kind == _slot_with_callbacks || handler->kind == _slot_group) &&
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
							short candidate = vocalization_evaluate_speaker(source_index, table, rule, candidate_index,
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

// Chooses the best speaker among the actors less than 8 units from the target, either those hostile to it or,
// with nonenemy set, the others. The event's target and source themselves do not count. Proximity adds up to 50
// percent for ranking only. Both class tests apply only if the target has an actor.
// When require_related is true, the speaker's class must lead the target's class.
// When require_related is false and same_type is true, the two classes must match.
// Without a target it searches the group in ai_index or that group's enemies. With neither a target nor a group it
// returns NONE and leaves the outputs untouched.
// @retail 0x20e720
long vocalization_choose_nearby_speaker(bool nonenemy, long ai_index, s_vocalization_table *table,
	s_vocalization_rule const *rule, long target_index, long source_index, long previous_index, bool require_related, bool same_type,
	long *tag_index, short *type, real *weight, real *player_weight_out)
{
	long result = NONE;
	// Without a position, use the whole group or search among its enemies.
	if (target_index == NONE)
	{
		if (ai_index != NONE)
		{
			if (nonenemy)
				return vocalization_choose_group_speaker(ai_index, table, rule, previous_index,
					tag_index, type, weight, player_weight_out);
			else
				return vocalization_choose_enemy_speaker(ai_index, table, rule, previous_index,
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
			short candidate = vocalization_evaluate_speaker(source_index, table, rule, candidate_index,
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

// Returns the squared distance between the event's target and source.
static inline real vocalization_distance_squared(point3f const *target, point3f const *source)
{
	vector3f difference;
	vector3d_from_points3d(target, source, &difference);
	return length_sq3f(&difference);
}

// Tests one rule against an event and adds a candidate to results if the rule matches and one of its speakers scores
// above zero. A rule that leaves open what the event tells, such as the team relation, loses some weight.
// @retail 0x20c440
void vocalization_evaluate_rule(s_vocalization_table *table, s_vocalization_rule const *rule, long target_index,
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
		((1 << ((s_object_header_datum *)g_object_headers->data)[source_index & k_object_pool_index_mask].type) & k_object_unit_mask))
		source_unit = source_index;
	bool eligible;
	s_vocalization_definition *definition;
	short line_type = rule->line_type;
	if (line_type < 0 || line_type >= table->count)
		eligible = false;
	else
	{
		definition = &table->entries[line_type];
		base_weight = VOCALIZATION_FIELD(definition, real, weight);
		eligible = true;
		// Prefer specific matches. The rule numbers actor classes from 1 and uses 0 for any class.
		// target_type and source_type number them from 0 and use NONE for a missing class.
		short required = rule->relation;
		if (!required)
		{
			if (team_relation != _vocalization_no_teams && team_relation != NONE)
				scale = k_unspecified_detail_weight;
		}
		else if (required != team_relation)
			eligible = false;
		if (eligible)
		{
			required = rule->detail;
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
			required = rule->target_actor_type - 1;
			short other_required = rule->source_actor_type - 1;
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
				rule->source_test, source_index, &scale);
	}
	if (eligible)
		eligible = vocalization_is_object_match(rule->target_test, target_index, &scale);
	if (eligible && rule->source_object_type)
		eligible = vocalization_has_object_type(
			source_index, rule->source_object_type, &scale);
	if (eligible && rule->target_object_type)
		eligible = vocalization_has_object_type(target_index, rule->target_object_type, &scale);
	// A match on distance or direction gives the line extra weight.
	if (eligible && rule->distance_test)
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
			switch (rule->distance_test)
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
					s_object_common_datum *object = OBJECT_DATUM_AT(target_index);
					vector3f direction;
					vector3d_from_points3d(&target_position, &source_position, &direction);
					eligible = dot3f(&object->forward, &direction) > 0.0f;
				}
				break;
			case _distance_near_behind:
				if (squared < k_direction_test_radius_squared)
				{
					s_object_common_datum *object = OBJECT_DATUM_AT(target_index);
					vector3f direction;
					vector3d_from_points3d(&target_position, &source_position, &direction);
					eligible = dot3f(&object->forward, &direction) < 0.0f;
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
		switch (rule->subject)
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
		switch (rule->speaker)
		{
		case _speaker_target:
			if (target_index != NONE)
			{
				chosen = target_index;
				chosen_type = vocalization_evaluate_speaker(source_index, table, rule, target_index,
					target_index, previous_index, &tag, &weight);
				if (weight > 0.0f)
					player_weight = vocalization_get_player_weight(target_index);
			}
			break;
		case _speaker_source:
			if (source_unit != NONE)
			{
				chosen = source_unit;
				chosen_type = vocalization_evaluate_speaker(source_index, table, rule, source_unit,
					target_index, previous_index, &tag, &weight);
				if (weight > 0.0f)
					player_weight = vocalization_get_player_weight(source_unit);
			}
			break;
		case _speaker_nearby_nonenemy:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, rule, target_index,
				source_index, previous_index, false, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_nearby_nonenemy_of_same_type:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, rule, target_index,
				source_index, previous_index, false, true, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_none:
			break;
		case _speaker_nearby_enemy:
			chosen = vocalization_choose_nearby_speaker(false, ai_index, table, rule, target_index,
				source_index, previous_index, false, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_vehicle_occupant:
			if (target_index != NONE)
				chosen = vocalization_choose_vehicle_speaker(table, rule, target_index, source_index, previous_index,
					&tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_joint_partner:
			if (target_index != NONE)
				chosen = vocalization_choose_joint_speaker(target_index, table, rule, source_index, previous_index,
					false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_group:
			if (ai_index != NONE)
				chosen = vocalization_choose_group_speaker(ai_index, table, rule, previous_index,
					&tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_nearby_leader:
			chosen = vocalization_choose_nearby_speaker(true, ai_index, table, rule, target_index,
				source_index, previous_index, true, false, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_joint_leader_type:
			chosen = vocalization_choose_joint_speaker(target_index, table, rule, source_index, previous_index,
				true, &tag, &chosen_type, &weight, &player_weight);
			break;
		case _speaker_clump:
			chosen = vocalization_choose_clump_speaker(table, rule, target_index, source_index, previous_index,
				&tag, &chosen_type, &weight, &player_weight);
			break;
		}
		// Combine the rule, speaker and player weights for the final draw.
		real final_weight = player_weight * weight * base_weight;
		if (chosen != NONE && final_weight > 0.0f)
		{
			results[*count].speaker_index = chosen;
			results[*count].target_index = response_target;
			results[*count].line_type = chosen_type;
			results[*count].sound_tag_index = tag;
			results[*count].weight = final_weight;
			++*count;
		}
	}
}

// Collects candidate lines and speakers from the rules of an event until the list fills. group_index is the event's
// number. In vocalization_request the requesting unit is the rule's target and the other object is its source.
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
	// The second pointer and the lookup below match the original's code.
	// The lookup finds &table->rule_groups[group_index] by counting pairs of shorts.
	s_vocalization_table const *rule_table = table;
	if (group_index >= 0 && group_index < rule_table->group_count)
	{
		s_vocalization_rule_group *group = (s_vocalization_rule_group *)((short *)table->rule_groups +
			group_index * (int)(sizeof(s_vocalization_rule_group) / sizeof(short)));
		// The rules share each participant's team and behavior class.
		if (target_index != NONE)
		{
			s_unit_record *object = UNIT_RECORD_AT(target_index);
			target_team = object->team;
			long actor_index = object->actor_index;
			if (actor_index != NONE)
				target_type = actor_get(actor_index)->behavior_class;
		}
		if (source_index != NONE)
		{
			// The source can be any object, but only a unit has a team and an actor.
			s_unit_record *object = UNIT_RECORD_AT(source_index);
			if ((1 << object->object_type) & k_object_unit_mask)
			{
				source_team = object->team;
				long actor_index = object->actor_index;
				if (actor_index != NONE)
					source_type = actor_get(actor_index)->behavior_class;
			}
		}
		// Dialogue rules distinguish allies who have turned hostile from other enemies.
		if (source_team == NONE && target_team == NONE)
			relation = _vocalization_no_teams;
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
				vocalization_evaluate_rule(table, &table->rules[index], target_index, source_index, previous_index,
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
		s_unit_record *speaker = UNIT_RECORD_AT(speaker_index);
		long team = speaker->team;
		short side = (short)ai_team_get_side((short)team);
		long absolute_index = record_index & k_record_pool_index_mask;
		// The queue and the record are addressed by bytes, with two hints that their pointers are set, to match the
		// original's code. The last argument to vocalization_notify_listeners is &record->context.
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

// Starts the queued lines on both sides once their scheduled tick has passed. A speaker who is busy with a line that
// may not be interrupted makes the new one wait. Removes lines that may no longer be spoken, with later replies in
// the same queue.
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
					s_vocalization_definition *definition = &table->entries[record->line_type];
					bool has_pending_event = false;
					if (vocalization_can_play_queued_line(node_index, table, &has_pending_event))
					{
						s_unit_record *speaker = UNIT_RECORD_AT(record->object_index);
						s_unit_dialogue_state *dialogue_state = (s_unit_dialogue_state *)((byte *)speaker + speaker->dialogue_offset);
						short line_priority = record->priority;
						if (TEST_FIELD_BIT(speaker->body_depleted) && line_priority != k_dead_speaker_priority)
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
						request.entry_index = record->line_type;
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
