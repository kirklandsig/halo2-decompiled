// @flags /O2 /arch:SSE /Gr
// The AI's group assault and its callouts, the pathfinding owners of placed scenery and machines,
// weapon type lookups in animation graphs and pooled lists of keyed references.
// For the assault, start at ai_assault_update.

#include "cluster_reference_lists.h"
#include "ai_assault_and_references.h"
#include "character_tag_accessors.h"
#include "object_datum.h"
#include "props.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "actor_datum.h"
#include "animation_graph_lookups.h"
#include "data_array.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "ai_actor_traversal.h"
#include <float.h>
#include <string.h>
#include "object_transforms.h"
#include "record_pool.h"
#include "ai.h"
#include "string_format_and_virtual_memory.h"
#include "unit_animation_control.h"
#include "scenery.h"

enum
{
	k_assault_tick_limit = 5000,
	k_assault_casualty_threshold = 3,
	k_assault_dialogue_priority = 0xe,
	_dialogue_assault_waiting = 0x10,
	_dialogue_assault_active = 0x11,
	_assault_limit_on_sighting = 0,
	_assault_limit_unseen = 1,
	_assault_limit_duration = 2
};

#define k_assault_casualty_timeout_seconds 10.0f
#define k_assault_callout_range 25.0f
#define k_assault_callout_bonus 24.0f
#define k_assault_callout_delay_span_seconds 1.3f
#define k_assault_callout_minimum_seconds 0.2f

enum
{
	k_any_weapon_type_flag = 1,
	k_any_weapon_class_flag = 2,
	k_any_animation_mode_flag = 4,
	k_weapon_lookup_step_count = 8,
	k_reference_label_capacity = 256,
	k_aligned_reference_size = 32,
	k_reference_alignment_bits = 5,
	k_byte_alignment_bits = 0
};

enum
{
	_pathfinding_skip_obstacle = 0,
	_pathfinding_bsp_owner = 1,
	_pathfinding_keep_obstacle = 2,
	_pathfinding_default = 3,
	_machine_keep_obstacle = 0,
	_machine_bsp_owner = 1,
	_machine_skip_obstacle = 2,
	k_object_has_pathfinding_flag = 0x400000,
	k_object_skip_pathfinding_obstacle_flag = 0x800000
};

// Scenario placement counts include objects that have not been created.
struct s_path_object_counts
{
	byte unknown00[0x50];
	long scenery_count;
	byte unknown54[0xa8 - 0x54];
	long machine_count;
};

CHECK_OFFSET(s_path_object_counts, scenery_count, 0x50);
CHECK_OFFSET(s_path_object_counts, machine_count, 0xa8);

__forceinline long path_count_placed_objects(s_path_object_counts const *counts)
{
	return (word)(counts->scenery_count + counts->machine_count);
}

// Fills objects with the indices of placed scenery, then machines, each in scenario order.
// Missing objects and BSP instances have slots set to NONE. Returns the slot count even if it exceeds
// maximum_count. A slot at or above maximum_count ends the walk for that object type.
// @retail 0x2960e0
long path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count)
{
	memset(objects, 0xff, maximum_count * sizeof(long));
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, k_object_scenery_flag, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long placement_index = NONE;
		if (scenario_find_placed_object((s_placement_identifier const *)((byte *)state.object +
			(long)offsetof(s_object_common_datum, identifier)), &placement_index))
		{
			short slot = (short)placement_index;
#if GAME_BUILD /* A place past 32,767 comes out negative, in front of objects. */
			if (slot < 0)
				break;
#endif
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}

	// Machines follow the entire scenery table, including its empty slots.
	s_path_object_counts const *base_counts = counts;
	object_iterator_new(&state.iterator, k_object_machine_flag, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long placement_index = NONE;
		if (scenario_find_placed_object((s_placement_identifier const *)((byte *)state.object +
			(long)offsetof(s_object_common_datum, identifier)), &placement_index))
		{
			short slot = (short)(base_counts->scenery_count + (short)placement_index);
#if GAME_BUILD
			if (slot < 0)
				break;
#endif
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}

	// The slot numbers and the BSP instance count use only the low short.
	short instance_count = (short)g_loaded_level_section->instance_count;
	for (short instance_index = 0; instance_index < instance_count; instance_index++)
	{
		short slot = (short)(path_count_placed_objects(counts) + instance_index);
#if GAME_BUILD
		if (slot < 0)
			break;
#endif
		if (slot >= maximum_count)
			break;
		objects[slot] = NONE;
	}
	return counts->scenery_count + counts->machine_count + instance_count;
}

// Returns the next matching weapon type in the animation graph, or NULL at the end.
// Tries exact names before wildcards. The caller keeps the output names between calls because
// the iterator reuses cached matches for the mode and weapon class.
// @retail 0x2963f0
s_graph_weapon_type *graph_weapon_type_iterate(s_graph_weapon_type_iterator *iterator, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	s_graph_weapon_type *result = NULL;

	while (!result)
	{
		if (iterator->step >= k_weapon_lookup_step_count)
		{
			break;
		}

		// A new mode invalidates the cached weapon class.
		if (!iterator->mode_entry)
		{
			if (iterator->step & k_any_animation_mode_flag)
			{
				if (iterator->mode == _string_id_any)
				{
					goto mode_found;
				}
				*found_mode = _string_id_any;
			}
			else
			{
				*found_mode = iterator->mode;
			}
			iterator->mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&iterator->graph->mode_count,
				*found_mode, (long)sizeof(s_graph_mode_entry));
			iterator->class_entry = NULL;
		}

	mode_found:
		// Skip a wildcard lookup if the requested name was already "any".
		if (iterator->mode_entry)
		{
			if (!iterator->class_entry)
			{
				if (iterator->step & k_any_weapon_class_flag)
				{
					if (iterator->weapon_class == _string_id_any)
					{
						goto class_found;
					}
					*found_weapon_class = _string_id_any;
				}
				else
				{
					*found_weapon_class = iterator->weapon_class;
				}
				iterator->class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&iterator->mode_entry->child_count, *found_weapon_class, (long)sizeof(s_graph_mode_entry));
			}
		class_found:
			if (iterator->class_entry)
			{
				if (iterator->step & k_any_weapon_type_flag)
				{
					if (iterator->weapon_type == _string_id_any)
					{
						goto type_found;
					}
					*found_weapon_type = _string_id_any;
				}
				else
				{
					*found_weapon_type = iterator->weapon_type;
				}
				result = (s_graph_weapon_type *)sorted_array_find_by_key((s_sorted_array *)&iterator->class_entry->child_count,
					*found_weapon_type, (long)sizeof(s_graph_weapon_type));

			type_found:
				// Advance past this type, dropping cached entries when their names change.
				iterator->step++;
				if (!(iterator->step & k_any_weapon_type_flag))
				{
					iterator->class_entry = NULL;
					if (!(iterator->step & k_any_weapon_class_flag))
					{
						iterator->mode_entry = NULL;
					}
				}
			}
			else
			{
				// Skip the exact and wildcard types for a missing class.
				iterator->step = (iterator->step + 2) & ~k_any_weapon_type_flag;
				if (!(iterator->step & k_any_weapon_class_flag))
				{
					iterator->mode_entry = NULL;
				}
			}
		}
		else
		{
			// A missing mode rules out every class and type below it.
			iterator->step = (iterator->step + 4) & ~(k_any_weapon_type_flag | k_any_weapon_class_flag);
			iterator->class_entry = NULL;
		}
	}
	return result;
}

// Resets the assault at the start of a map, leaving unseen_ticks and was_target_seen untouched.
// @retail 0x295970
void ai_assault_reset(void)
{
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	state->phase = _assault_waiting;
	state->phase_ticks = 0;
	state->casualty_count = 0;
	state->eligible_actor_count = 0;
	state->last_casualty_time = NONE;
	long speaker = 0;
	do
	{
		state->speaker_delay_ticks[speaker] = 0;
		state->speaker_actor_indices[speaker] = NONE;
		speaker++;
	}
	while (speaker < k_assault_speaker_count);
}

// Creates a pool for reference lists. Each record holds a list header followed by size bytes of payload.
// Only records whose total size equals k_aligned_reference_size get the extra alignment.
// @retail 0x296270
s_record_pool *reference_list_create_pool(char const *name, long size, long maximum_count)
{
	s_record_pool *result = NULL;
	char label[k_reference_label_capacity];
	string_format_bounded(label, sizeof(label), "%s reference", name);
	// Before the header size is added, the payload size is read from the stack to match the original's code.
	long *size_reference = &size;
	size = *(volatile long *)size_reference + (long)sizeof(s_data_reference);
	if (size == k_aligned_reference_size)
		result = data_new(label, maximum_count, size, k_reference_alignment_bits, g_game_state_allocator);
	else
		result = data_new(label, maximum_count, size, k_byte_alignment_bits, g_game_state_allocator);
	return result;
}

// @retail 0x296230
short path_get_object_owner_index(long object_index)
{
	short result = NONE;
	s_pathfinding_object *object = (s_pathfinding_object *)object_get(object_index);
	if (object->type == _object_kind_scenery)
		result = object->scenery_pathfinding_index;
	else if (object->type == _object_kind_machine)
		result = object->machine_pathfinding_index;
	return result;
}

// Copies a new payload into the first reference with the requested key.
// @retail 0x2962e0
void reference_list_update_payload(s_record_pool *pool, long *head, long key, long payload_size, void const *payload)
{
	long index = *head;
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & 0xffff) * pool->size);
		if (entry->data_index == key)
		{
			memcpy(entry + 1, payload, payload_size);
			break;
		}
		index = entry->next_reference_index;
	}
}

void ai_assault_schedule_dialogue(bool ending_assault);

#define ASSAULT_STATE ((s_ai_assault_state *)g_ai_assault_state)

// Starts and ends the group assault and requests its callouts. A run of casualties starts the assault.
// The AI globals tag limits its duration and how long its members can lose sight of their targets.
// Reads the shared state at each use so the compiler reloads it across dialogue calls.
// @retail 0x2959c0
void ai_assault_update()
{
	s_tag_header_globals *settings = g_globals_tag;
	long game_time = g_game_time_globals->game_time;

	if (settings->ai_globals_count > 0 && settings->ai_globals->timing_block_count > 0)
	{
		real *limits = settings->ai_globals->time_limits;

		ASSAULT_STATE->phase_ticks++;
		if (ASSAULT_STATE->phase_ticks > k_assault_tick_limit)
			ASSAULT_STATE->phase_ticks = k_assault_tick_limit;

		// A long gap after the latest casualty breaks the run.
		if (ASSAULT_STATE->last_casualty_time != NONE)
		{
			long casualty_timeout_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_assault_casualty_timeout_seconds);

			if (game_time - ASSAULT_STATE->last_casualty_time > casualty_timeout_ticks)
			{
				ASSAULT_STATE->last_casualty_time = NONE;
				ASSAULT_STATE->casualty_count = 0;
			}
		}

		// Deliver calls due in the current phase before a phase change can replace them.
		for (short speaker = 0; speaker < k_assault_speaker_count; speaker++)
		{
			if (ASSAULT_STATE->speaker_delay_ticks[speaker] > 0 && --ASSAULT_STATE->speaker_delay_ticks[speaker] == 0)
			{
				s_actor_view *actor = actor_get(ASSAULT_STATE->speaker_actor_indices[speaker]);

				if (actor->unit_index != NONE)
				{
					if (ASSAULT_STATE->phase == _assault_waiting)
						unit_dialogue_submit_fallback_then_entry(_dialogue_assault_waiting, NONE,
							actor->unit_index, k_assault_dialogue_priority, NULL);
					else
						unit_dialogue_submit_fallback_then_entry(_dialogue_assault_active, NONE,
							actor->unit_index, k_assault_dialogue_priority, NULL);
				}
			}
		}

		// On a new sighting, check the length of the preceding gap before clearing it.
		short next_phase;
		switch (ASSAULT_STATE->phase)
		{
		case _assault_waiting:
			if (ASSAULT_STATE->casualty_count < k_assault_casualty_threshold)
				break;
			next_phase = _assault_active;
			ai_assault_schedule_dialogue(false);
			goto reset;
		case _assault_active:
			if (ASSAULT_STATE->phase_ticks >
					real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_duration]) ||
				ASSAULT_STATE->unseen_ticks >
					real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_unseen]) ||
				(ASSAULT_STATE->was_target_seen &&
					ASSAULT_STATE->unseen_ticks >
						real_to_long(g_game_time_globals->ticks_per_second * limits[_assault_limit_on_sighting])))
			{
				next_phase = _assault_waiting;
				ai_assault_schedule_dialogue(true);
reset:
				ASSAULT_STATE->phase = next_phase;
				ASSAULT_STATE->phase_ticks = 0;
				ASSAULT_STATE->casualty_count = 0;
				ASSAULT_STATE->unseen_ticks = 0;
			}
			break;
		}

		// A perceived or just-lost target from any member resets the timer.
		if (ASSAULT_STATE->was_target_seen)
			ASSAULT_STATE->unseen_ticks = 0;
		else
		{
			ASSAULT_STATE->unseen_ticks++;
			if (ASSAULT_STATE->unseen_ticks > k_assault_tick_limit)
				ASSAULT_STATE->unseen_ticks = k_assault_tick_limit;
		}
		ASSAULT_STATE->was_target_seen = false;
	}
}

#undef ASSAULT_STATE

// Unlinks and frees the first reference with the requested key.
// @retail 0x296330
void reference_list_unlink_first_match(s_record_pool *pool, long *head, long key)
{
	while (*head != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (*head & 0xffff) * pool->size);
		if (entry->data_index == key)
		{
			long next = entry->next_reference_index;
			record_pool_release(pool, *head);
			*head = next;
			break;
		}
		head = &entry->next_reference_index;
	}
}

// @retail 0x296370
bool reference_list_has_key(long *head, s_record_pool *pool, long key)
{
	bool result = false;
	long index = *head;
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & 0xffff) * pool->size);
		if (entry->data_index == key)
		{
			result = true;
			break;
		}
		index = entry->next_reference_index;
	}
	return result;
}

// Releases every pooled reference starting at the supplied list index.
// @retail 0x2963b0
void reference_list_free(s_record_pool *pool, long index)
{
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & 0xffff) * pool->size);
		long next = entry->next_reference_index;
		record_pool_release(pool, index);
		index = next;
	}
}

// The character's assault bit controls both casualty counting and eligibility to speak.
struct s_ai_assault_flags
{
	dword other0 : _character_assault_bit;
	dword assault_eligible : 1;
	dword other4 : 28;
};

// As in actor_create, stop at the first character with general settings, even if its assault bit is clear.
// Keep the parent walk inline here so the speaker loop reads the eligibility bit directly.
__forceinline s_ai_assault_flags *ai_assault_get_character_flags(long actor_index)
{
	long index = actor_get(actor_index)->character_index;
	while (index != NONE)
	{
		s_character_definition *definition = (s_character_definition *)g_tag_instances[index & 0xffff].bytes;
		if (definition->general_settings.count > 0)
			return (s_ai_assault_flags *)definition->general_settings.address;
		index = definition->parent_index;
	}
	return NULL;
}

__forceinline short ai_assault_find_score(real const *scores, real cutoff)
{
	for (short speaker = 0; speaker < k_assault_speaker_count; speaker++)
	{
		if (scores[speaker] == cutoff)
			return speaker;
	}
	return NONE;
}

// Picks eligible actors to announce the start or end of the assault and staggers their calls.
// Favors nearby targets. At the end of the assault, targets within range that are outside the
// perceived and just-lost states earn a bonus.
// @retail 0x295bd0
void ai_assault_schedule_dialogue(bool ending_assault)
{
	short speaker_count = 0;
	real cutoff = 0.0f;
	real scores[k_assault_speaker_count];
	memset(scores, 0, sizeof(scores));
	long actor_indices[k_assault_speaker_count];
	memset(actor_indices, 0xff, sizeof(actor_indices));

	// Only active actors with an eligible character and a unit can speak.
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		s_ai_assault_flags *flags = ai_assault_get_character_flags(iterator.actor_index);
		if (!flags)
			continue;
		bool enabled = (bool)flags->assault_eligible;
		// Written this way to match the original's code.
		volatile bool eligibility_copy = enabled;
		if (enabled && actor->unit_index != NONE)
		{
			real score = 0.0f;
			long prop_ref_index = actor->prop_ref_index;
			if (prop_ref_index != NONE)
			{
				s_prop_node_view *prop = prop_node_get(prop_ref_index);
				if (prop->distance < k_assault_callout_range)
				{
					if (ending_assault && (prop->state < _prop_perceived || prop->state > _prop_just_lost))
						score = k_assault_callout_bonus;
					score += k_assault_callout_range - prop->distance;
				}
			}

			// Fill empty slots first, then replace the first speaker at the cutoff.
			if (score > cutoff)
			{
				short slot;
				if (speaker_count < k_assault_speaker_count)
					slot = speaker_count;
				else
					slot = ai_assault_find_score(scores, cutoff);
				if (slot != NONE)
				{
					actor_indices[slot] = iterator.actor_index;
					scores[slot] = score;
					if (speaker_count < k_assault_speaker_count)
						speaker_count++;
					if (speaker_count >= k_assault_speaker_count)
					{
						cutoff = FLT_MAX;
						real const *current = scores;
						long remaining = k_assault_speaker_count;
						do
						{
							if (cutoff > *current)
								// The new score becomes the cutoff even if a lower score remains.
								cutoff = score;
							current++;
						}
						while (--remaining);
					}
				}
			}
		}
	}

	// Cancel the previous phase's calls, then stagger the new speakers.
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	long speaker = 0;
	do
	{
		state->speaker_delay_ticks[speaker] = 0;
		state->speaker_actor_indices[speaker] = NONE;
		speaker++;
	}
	while (speaker < k_assault_speaker_count);
	if (speaker_count > 0)
	{
		s_game_time_globals *clock = g_game_time_globals;
		dword *seed = &g_random_seeds->deterministic_seed;
		for (short slot = 0; slot < speaker_count; slot++)
		{
			*seed = k_random_multiplier * *seed + k_random_increment;
			real delay_seconds = (real)(*seed >> k_random_result_shift) * k_slot_random_scale;
			delay_seconds *= k_assault_callout_delay_span_seconds;
			delay_seconds += k_assault_callout_minimum_seconds;
			state->speaker_delay_ticks[slot] = (short)real_to_long(delay_seconds * clock->ticks_per_second);
			state->speaker_actor_indices[slot] = actor_indices[slot];
		}
	}
}

struct s_machine_pathfinding_definition
{
	byte unknown00[0x130];
	short pathfinding_policy;
};
CHECK_OFFSET(s_machine_pathfinding_definition, pathfinding_policy, 0x130);

struct s_path_owner_reference
{
	short unknown00;
	short owner_index;
};
CHECK_SIZE(s_path_owner_reference, 4);

// Scenery and machine placements store their per-BSP owner arrays at different offsets.
struct s_path_object_placement
{
	byte unknown00[0x40];
	long machine_owner_count;
	s_path_owner_reference *machine_owners;
	byte unknown48[8];
	long scenery_owner_count;
	s_path_owner_reference *scenery_owners;
};

// Keep this inline declaration for the original compiler's choice of calls. The definition is in
// object_transforms.cpp.
inline void object_refresh_cluster_record(long object_index);

// Binds placed scenery and machines to the BSP's pathfinding data according to their obstacle policies.
// Rebinding clears the old owner. A previously set skip flag survives the change of BSP.
// @retail 0x295e60
void path_bind_objects_to_bsp(short bsp_index)
{
	struct
	{
		s_pathfinding_object *object;
		s_object_table_cursor iterator;
	} state;

	// Scenery placements can override the definition's pathfinding policy.
	object_iterator_new(&state.iterator, k_object_scenery_flag, 0);
	while ((state.object = (s_pathfinding_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object(
			(s_placement_identifier const *)((byte *)state.object + (long)offsetof(s_object_common_datum, identifier)), NULL);
		dword *flags = &state.object->flags;
		*flags &= ~k_object_has_pathfinding_flag;
		state.object->scenery_pathfinding_index = NONE;
		if (placement)
		{
			switch (scenery_get_pathfinding_policy(state.object->definition_index, (s_scenery_placement *)placement))
			{
			case _pathfinding_skip_obstacle:
			case _pathfinding_default:
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			case _pathfinding_bsp_owner:
				if (bsp_index < placement->scenery_owner_count)
				{
					s_path_owner_reference *entry = &placement->scenery_owners[bsp_index];
					state.object->scenery_pathfinding_index = entry->owner_index;
					if (entry->owner_index != NONE)
						*flags |= k_object_has_pathfinding_flag;
				}
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}

	// Machine definitions number the policies differently. Translate before binding the owner.
	object_iterator_new(&state.iterator, k_object_machine_flag, 0);
	while ((state.object = (s_pathfinding_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object(
			(s_placement_identifier const *)((byte *)state.object + (long)offsetof(s_object_common_datum, identifier)), NULL);
		dword *flags = &state.object->flags;
		*flags &= ~k_object_has_pathfinding_flag;
		state.object->machine_pathfinding_index = NONE;
		if (placement)
		{
			short policy = _pathfinding_default;
			if (state.object->definition_index != NONE)
			{
				s_machine_pathfinding_definition *definition = (s_machine_pathfinding_definition *)
					g_tag_instances[state.object->definition_index & 0xffff].bytes;
				switch (definition->pathfinding_policy)
				{
				case _machine_keep_obstacle:
					policy = _pathfinding_keep_obstacle;
					break;
				case _machine_bsp_owner:
					policy = _pathfinding_bsp_owner;
					break;
				case _machine_skip_obstacle:
					policy = _pathfinding_skip_obstacle;
					break;
				default:
					policy = _pathfinding_default;
					break;
				}
			}

			// An absent owner still leaves the skip flag set under the BSP policy.
			switch (policy)
			{
			case _pathfinding_skip_obstacle:
			case _pathfinding_default:
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			case _pathfinding_bsp_owner:
				if (bsp_index < placement->machine_owner_count)
				{
					s_path_owner_reference *entry = &placement->machine_owners[bsp_index];
					state.object->machine_pathfinding_index = entry->owner_index;
					if (entry->owner_index != NONE)
						*flags |= k_object_has_pathfinding_flag;
				}
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}
}
