// @flags /O2 /arch:SSE /Gr
/* Several small parts: the group assault of the ai with its phases and callouts, lists of keyed references
   in a pool, the ties between placed scenery and machines and the pathfinding data, the search of an
   animation graph's weapon types and the lookup of a point in a collision surface tree. */

#include "base_definitions.h"
#include "animation_graph_lookups.h"
#include "data_array.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "ai_actor_traversal.h"
#include <float.h>
#include <string.h>

/* the string id of "any", the name an animation graph uses for its fallbacks */
#define ANY_NAME 0x30000d9

struct s_scenario_identifier_ab;
void *__stdcall scenario_find_placed_object(s_scenario_identifier_ab const *identifier, long *index_out);

/* the scenario's counts of placed scenery and of placed machines */
struct s_path_object_counts
{
	byte unknown00[0x50];
	long first_count;
	byte unknown54[0xa8 - 0x54];
	long second_count;
};

__forceinline long path_count_placed_objects(s_path_object_counts const *counts)
{
	return (word)(counts->first_count + counts->second_count);
}

// Fills objects with the objects of the scenario's scenery, then of its machines, each in scenario order.
// Pieces that do not exist now stay -1, and so do the slots behind them, one for each entry that the loaded
// bsp counts at +0x140. Returns the number of slots, which can be more than maximum_count.
// @retail 0x2960e0
long path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count)
{
	memset(objects, 0xff, maximum_count * sizeof(long));
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, 0x40, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long index = NONE;
		if (scenario_find_placed_object((s_scenario_identifier_ab const *)((byte *)state.object + 0xa4), &index))
		{
			short slot = (short)index;
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}
	s_path_object_counts const *base_counts = counts;
	object_iterator_new(&state.iterator, 0x80, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long index = NONE;
		if (scenario_find_placed_object((s_scenario_identifier_ab const *)((byte *)state.object + 0xa4), &index))
		{
			short slot = (short)(base_counts->first_count + (short)index);
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}
	short extra_count = *(short *)((byte *)g_loaded_level_section + 0x140);
	for (short i = 0; i < extra_count; i++)
	{
		short slot = (short)(path_count_placed_objects(counts) + i);
		if (slot >= maximum_count)
			break;
		objects[slot] = NONE;
	}
	return counts->first_count + counts->second_count + extra_count;
}

// Tries exact names first. Bits 0, 1 and 2 of step substitute "any" for weapon type, class and mode.
// Returns NULL after the last match. Keep the output names between calls because cached mode and
// class entries skip the corresponding name lookups.
// @retail 0x2963f0
s_graph_weapon_type *graph_weapon_type_iterate(s_graph_weapon_type_iterator *iterator, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	s_graph_weapon_type *result = NULL;

	while (!result)
	{
		if (iterator->step >= 8)
		{
			break;
		}
		if (!iterator->mode_entry)
		{
			if (iterator->step & 4)
			{
				if (iterator->mode == ANY_NAME)
				{
					goto mode_found;
				}
				*found_mode = ANY_NAME;
			}
			else
			{
				*found_mode = iterator->mode;
			}
			iterator->mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&iterator->graph->mode_count,
				*found_mode, 0x14);
			iterator->class_entry = NULL;
		}
	mode_found:
		if (iterator->mode_entry)
		{
			if (!iterator->class_entry)
			{
				if (iterator->step & 2)
				{
					if (iterator->weapon_class == ANY_NAME)
					{
						goto class_found;
					}
					*found_weapon_class = ANY_NAME;
				}
				else
				{
					*found_weapon_class = iterator->weapon_class;
				}
				iterator->class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&iterator->mode_entry->child_count, *found_weapon_class, 0x14);
			}
		class_found:
			if (iterator->class_entry)
			{
				if (iterator->step & 1)
				{
					if (iterator->weapon_type == ANY_NAME)
					{
						goto type_found;
					}
					*found_weapon_type = ANY_NAME;
				}
				else
				{
					*found_weapon_type = iterator->weapon_type;
				}
				result = (s_graph_weapon_type *)sorted_array_find_by_key((s_sorted_array *)&iterator->class_entry->child_count,
					*found_weapon_type, 0x34);
			type_found:
				iterator->step++;
				if (!(iterator->step & 1))
				{
					iterator->class_entry = NULL;
					if (!(iterator->step & 2))
					{
						iterator->mode_entry = NULL;
					}
				}
			}
			else
			{
				iterator->step = (iterator->step + 2) & ~1;
				if (!(iterator->step & 2))
				{
					iterator->mode_entry = NULL;
				}
			}
		}
		else
		{
			iterator->step = (iterator->step + 4) & ~3;
			iterator->class_entry = NULL;
		}
	}
	return result;
}

extern void *g_ai_assault_state;

/* Eligible actors share phase 0 while waiting and phase 1 during the assault.
   unseen_ticks counts ticks without a target in sight. indices holds up to three speakers,
   and counts holds each speaker's delay in ticks. */
struct s_ai_assault_state
{
	short phase;
	short phase_ticks;
	short unseen_ticks;
	short eligible_actor_count;
	short casualty_count;
	short field0a;
	long last_casualty_time;
	bool was_target_seen;
	byte field11;
	short counts[3];
	long indices[3];
};

// Resets the assault at the start of a map.
// @retail 0x295970
void ai_assault_reset(void)
{
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	state->phase = 0;
	state->phase_ticks = 0;
	state->casualty_count = 0;
	state->eligible_actor_count = 0;
	state->last_casualty_time = NONE;
	long i = 0;
	do
	{
		state->counts[i] = 0;
		state->indices[i] = NONE;
		i++;
	}
	while (i < 3);
}

char *string_format_bounded(char *buffer, long size, char const *format, ...);

// Creates a pool for reference lists. Each record is a header of 12 bytes (s_reference_list_entry) and size
// bytes of payload. Records of 32 bytes are also aligned to 32.
// @retail 0x296270
s_record_pool *reference_list_create_pool(char const *name, long size, long count)
{
	s_record_pool *result = NULL;
	char label[256];
	string_format_bounded(label, sizeof(label), "%s reference", name);
	long *size_reference = &size;
	size = *(volatile long *)size_reference + 12;
	if (size == 32)
		result = data_new(label, count, size, 5, g_game_state_allocator);
	else
		result = data_new(label, count, size, 0, g_game_state_allocator);
	return result;
}

struct s_path_object_view
{
	byte unknown00[0xaa];
	byte type;
	byte unknownab[0x130 - 0xab];
	short scenery_owner_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_owner_index;
};

// Returns the index that path_bind_objects_to_bsp stored on a piece of scenery (type 6) or a machine (type
// 7), or -1 for other objects.
// @retail 0x296230
short path_get_object_owner_index(long object_index)
{
	short result = NONE;
	s_path_object_view *object = (s_path_object_view *)object_get(object_index);
	if (object->type == 6)
		result = object->scenery_owner_index;
	else if (object->type == 7)
		result = object->machine_owner_index;
	return result;
}

/* the header of a reference; the payload follows it */
struct s_reference_list_entry
{
	long unknown00;
	long key;
	long next;
};

// Copies a new payload into the first reference with the requested key.
// @retail 0x2962e0
void reference_list_update_payload(s_record_pool *pool, long *head, long key, long size, void const *value)
{
	long index = *head;
	while (index != NONE)
	{
		s_reference_list_entry *entry = (s_reference_list_entry *)(pool->data + (index & 0xffff) * pool->size);
		if (entry->key == key)
		{
			memcpy(entry + 1, value, size);
			break;
		}
		index = entry->next;
	}
}

/* The time_limits entries are in seconds. Entry 0 limits time out of sight when a target comes
   back into view. Entry 1 limits time out of sight on any tick. Entry 2 limits assault duration. */
struct s_ai_assault_settings
{
	byte field_0[0x120];
	long timing_block_count;
	real *time_limits;
};

struct s_ai_assault_globals_view
{
	byte field_0[0xc8];
	long ai_globals_count;
	s_ai_assault_settings *assault_settings;
};

bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
void ai_assault_schedule_dialogue(bool prefer_selected);

// Three counted casualties start an assault. The count expires after more than 10 seconds without
// another casualty. A time limit ends the assault. Each transition schedules callouts, with line
// 0x11 requested during the assault and 0x10 while waiting.
// @retail 0x2959c0
void ai_assault_update()
{
	s_ai_assault_globals_view *settings = (s_ai_assault_globals_view *)g_globals_tag;
	long game_time = g_game_time_globals->game_time;

	if (settings->ai_globals_count > 0 && settings->assault_settings->timing_block_count > 0)
	{
		real *limits = settings->assault_settings->time_limits;

		((s_ai_assault_state *)g_ai_assault_state)->phase_ticks++;
		if (((s_ai_assault_state *)g_ai_assault_state)->phase_ticks > 5000)
			((s_ai_assault_state *)g_ai_assault_state)->phase_ticks = 5000;
		if (((s_ai_assault_state *)g_ai_assault_state)->last_casualty_time != NONE)
		{
			long timeout = real_to_long(g_game_time_globals->ticks_per_second * 10.0f);

			if (game_time - ((s_ai_assault_state *)g_ai_assault_state)->last_casualty_time > timeout)
			{
				((s_ai_assault_state *)g_ai_assault_state)->last_casualty_time = NONE;
				((s_ai_assault_state *)g_ai_assault_state)->casualty_count = 0;
			}
		}
		for (short i = 0; i < 3; i++)
		{
			if (((s_ai_assault_state *)g_ai_assault_state)->counts[i] > 0 && --((s_ai_assault_state *)g_ai_assault_state)->counts[i] == 0)
			{
				s_actor_view *actor = actor_get(((s_ai_assault_state *)g_ai_assault_state)->indices[i]);

				if (actor->unit_index != NONE)
				{
					if (((s_ai_assault_state *)g_ai_assault_state)->phase == 0)
						unit_submit_entry_request(0x10, NONE, actor->unit_index, 0xe, NULL);
					else
						unit_submit_entry_request(0x11, NONE, actor->unit_index, 0xe, NULL);
				}
			}
		}
		short mode;
		switch (((s_ai_assault_state *)g_ai_assault_state)->phase)
		{
		case 0:
			if (((s_ai_assault_state *)g_ai_assault_state)->casualty_count < 3)
				break;
			mode = 1;
			ai_assault_schedule_dialogue(false);
			goto reset;
		case 1:
			if (((s_ai_assault_state *)g_ai_assault_state)->phase_ticks > real_to_long(g_game_time_globals->ticks_per_second * limits[2]) ||
				((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks > real_to_long(g_game_time_globals->ticks_per_second * limits[1]) ||
				(((s_ai_assault_state *)g_ai_assault_state)->was_target_seen && ((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks > real_to_long(g_game_time_globals->ticks_per_second * limits[0])))
			{
				mode = 0;
				ai_assault_schedule_dialogue(true);
reset:
				((s_ai_assault_state *)g_ai_assault_state)->phase = mode;
				((s_ai_assault_state *)g_ai_assault_state)->phase_ticks = 0;
				((s_ai_assault_state *)g_ai_assault_state)->casualty_count = 0;
				((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks = 0;
			}
			break;
		}
		if (((s_ai_assault_state *)g_ai_assault_state)->was_target_seen)
			((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks = 0;
		else
		{
			((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks++;
			if (((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks > 5000)
				((s_ai_assault_state *)g_ai_assault_state)->unseen_ticks = 5000;
		}
		((s_ai_assault_state *)g_ai_assault_state)->was_target_seen = false;
	}
}

// Unlinks and frees the first reference with the requested key.
// @retail 0x296330
void reference_list_unlink_first_match(s_record_pool *pool, long *head, long key)
{
	while (*head != NONE)
	{
		s_reference_list_entry *entry = (s_reference_list_entry *)(pool->data + (*head & 0xffff) * pool->size);
		if (entry->key == key)
		{
			long next = entry->next;
			record_pool_release(pool, *head);
			*head = next;
			break;
		}
		head = &entry->next;
	}
}

// @retail 0x296370
bool reference_list_has_key(long *head, s_record_pool *pool, long key)
{
	bool result = false;
	long index = *head;
	while (index != NONE)
	{
		s_reference_list_entry *entry = (s_reference_list_entry *)(pool->data + (index & 0xffff) * pool->size);
		if (entry->key == key)
		{
			result = true;
			break;
		}
		index = entry->next;
	}
	return result;
}

// Releases every pooled reference starting at the supplied list index.
// @retail 0x2963b0
void reference_list_free(s_record_pool *pool, long index)
{
	while (index != NONE)
	{
		s_reference_list_entry *entry = (s_reference_list_entry *)(pool->data + (index & 0xffff) * pool->size);
		long next = entry->next;
		record_pool_release(pool, index);
		index = next;
	}
}

/* A node splits the plane by a line. A child with 0x8000 set is a surface index, or -1 for none. */
struct s_collision_bsp2d_node
{
	point2f normal;
	real distance;
	short children[2];
};

struct s_collision_bsp2d_tree
{
	long count;
	s_collision_bsp2d_node *nodes;
};

// Returns the surface that holds a point projected onto the tree's plane, or -1.
// @retail 0x296520
long collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long index, point2f const *point)
{
	while (!(index & 0x8000))
	{
		s_collision_bsp2d_node *node = &tree->nodes[index & 0x7fff];
		real distance = node->normal.y * point->y + node->normal.x * point->x - node->distance;
		index = node->children[distance >= 0.0f ? 1 : 0];
	}
	if (index != NONE)
		return index & 0x7fff;
	return NONE;
}

/* the character's general settings; enabled lets its actors take part in the assault */
struct s_ai_assault_flags
{
	dword other0 : 3;
	dword enabled : 1;
	dword other4 : 28;
};

struct s_ai_assault_character
{
	byte unknown00[8];
	long parent;
	byte unknown0c[0x34 - 0xc];
	long count;
	s_ai_assault_flags *entries;
};

// Finds the settings of the actor's character, or else of the nearest parent that has some.
__forceinline s_ai_assault_flags *ai_assault_get_character_flags(long actor_index)
{
	long index = actor_get(actor_index)->character_index;
	while (index != NONE)
	{
		s_ai_assault_character *definition = (s_ai_assault_character *)g_tag_instances[index & 0xffff].bytes;
		if (definition->count > 0)
			return definition->entries;
		index = definition->parent;
	}
	return NULL;
}

__forceinline short ai_assault_find_score(real const *scores, real value)
{
	for (short i = 0; i < 3; i++)
	{
		if (scores[i] == value)
			return i;
	}
	return NONE;
}

// Picks up to three active, eligible speakers with units and delays their calls by 0.2 to 1.5 seconds.
// Targets closer than 25 score 25 minus their distance. With prefer_selected set, target states
// outside 1 and 2 earn 24 extra points.
// @retail 0x295bd0
void ai_assault_schedule_dialogue(bool prefer_selected)
{
	short count = 0;
	real minimum = 0.0f;
	real scores[3];
	memset(scores, 0, sizeof(scores));
	long indices[3];
	memset(indices, 0xff, sizeof(indices));
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		s_ai_assault_flags *flags = ai_assault_get_character_flags(iterator.actor_index);
		if (!flags)
			continue;
		bool enabled = (bool)flags->enabled;
		// Written this way to match the original's code.
		volatile bool flag_copy = enabled;
		if (enabled && actor->unit_index != NONE)
		{
			real score = 0.0f;
			long prop_index = *(long *)((byte *)actor + 0x338);
			if (prop_index != NONE)
			{
				s_prop_node_view *prop = prop_node_get(prop_index);
				if (prop->distance < 25.0f)
				{
					if (prefer_selected && (prop->state < 1 || prop->state > 2))
						score = 24.0f;
					score += 25.0f - prop->distance;
				}
			}
			if (score > minimum)
			{
				short slot;
				if (count < 3)
					slot = count;
				else
					slot = ai_assault_find_score(scores, minimum);
				if (slot != NONE)
				{
					indices[slot] = iterator.actor_index;
					scores[slot] = score;
					if (count < 3)
						count++;
					if (count >= 3)
					{
						minimum = FLT_MAX;
						real const *current = scores;
						long remaining = 3;
						do
						{
							if (minimum > *current)
								// The original takes the new score here, not *current, so this need not be the lowest.
								minimum = score;
							current++;
						}
						while (--remaining);
					}
				}
			}
		}
	}
	s_ai_assault_state *state = (s_ai_assault_state *)g_ai_assault_state;
	long i = 0;
	do
	{
		state->counts[i] = 0;
		state->indices[i] = NONE;
		i++;
	}
	while (i < 3);
	if (count > 0)
	{
		s_game_time_globals *clock = g_game_time_globals;
		dword *seed = &g_random_seeds->deterministic_seed;
		for (short i = 0; i < count; i++)
		{
			*seed = 1664525 * *seed + 1013904223;
			real time = (real)(*seed >> 16) * (1.f / 65535.f);
			time *= 1.3f;
			time += 0.2f;
			state->counts[i] = (short)real_to_long(time * clock->ticks_per_second);
			state->indices[i] = indices[i];
		}
	}
}

/* the scenery or machine object, whose index into the pathfinding data differs for each structure bsp */
struct s_path_object_binding
{
	long definition_index;
	dword flags;
	byte unknown008[0x130 - 8];
	short scenery_owner_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_owner_index;
};

struct s_path_owner_reference
{
	short field_0;
	short value;
};

/* its placement in the scenario, with one such index for each structure bsp */
struct s_path_object_placement
{
	byte unknown00[0x40];
	long machine_owner_count;
	s_path_owner_reference *machine_owners;
	byte unknown48[8];
	long scenery_owner_count;
	s_path_owner_reference *scenery_owners;
};

struct s_scenery_placement;
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement);
inline void object_refresh_cluster_record(long object_index);

// Binds placed scenery and machines to the BSP. Policy 1 sets 0x400000 for a valid owner index.
// Policies 0, 1 and 3 set 0x800000 to skip the obstacle unless 0x400000 restricts the sphere test
// instead. Rebinding clears 0x400000 but leaves any existing 0x800000 set.
// @retail 0x295e60
void path_bind_objects_to_bsp(short bsp_index)
{
	struct
	{
		s_path_object_binding *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, 0x40, 0);
	while ((state.object = (s_path_object_binding *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object((s_scenario_identifier_ab const *)((byte *)state.object + 0xa4), NULL);
		dword *flags = &state.object->flags;
		*flags &= ~0x400000;
		state.object->scenery_owner_index = NONE;
		if (placement)
		{
			switch (scenery_get_pathfinding_policy(state.object->definition_index, (s_scenery_placement *)placement))
			{
			case 0:
			case 3:
				*flags |= 0x800000;
				break;
			case 1:
				if (bsp_index < placement->scenery_owner_count)
				{
					s_path_owner_reference *entry = &placement->scenery_owners[bsp_index];
					state.object->scenery_owner_index = entry->value;
					if (entry->value != NONE)
						*flags |= 0x400000;
				}
				*flags |= 0x800000;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}
	object_iterator_new(&state.iterator, 0x80, 0);
	while ((state.object = (s_path_object_binding *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object((s_scenario_identifier_ab const *)((byte *)state.object + 0xa4), NULL);
		dword *flags = &state.object->flags;
		*flags &= ~0x400000;
		state.object->machine_owner_index = NONE;
		if (placement)
		{
			short mode = 3;
			if (state.object->definition_index != NONE)
			{
				byte *definition = g_tag_instances[state.object->definition_index & 0xffff].bytes;
				switch (*(short *)(definition + 0x130))
				{
				case 0: mode = 2; break;
				case 1: mode = 1; break;
				case 2: mode = 0; break;
				default: mode = 3; break;
				}
			}
			switch (mode)
			{
			case 0:
			case 3:
				*flags |= 0x800000;
				break;
			case 1:
				if (bsp_index < placement->machine_owner_count)
				{
					s_path_owner_reference *entry = &placement->machine_owners[bsp_index];
					state.object->machine_owner_index = entry->value;
					if (entry->value != NONE)
						*flags |= 0x400000;
				}
				*flags |= 0x800000;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}
}
