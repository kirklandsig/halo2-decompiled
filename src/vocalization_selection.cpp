// @flags /O2 /Ob1 /arch:SSE /Gr
/* Chooses who speaks which line of dialogue for an event, and runs the two queues in which the lines wait for
   their turn. The file also holds the portals that machines open and close, the path points that move with an
   object's nodes, and the wind of a level. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "data_array.h"
#include "havok_bsp_surface_keys.h"
#include "object_iterator.h"
#include "matrix_products.h"
#include "path_point_positions.h"
#include "particle_direction_cells.h"
#include "game_time_delay.h"
#include "vector_magnitudes.h"
#include "vector_angles.h"
#include "slot_handler.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
static __forceinline long real_to_long(real value);

void machine_portals_apply_initial_flags(void);
void machine_portals_assign_references(void);

// Prepares the portals of a new BSP: opens all 512, gives the machines the portals they control, and closes
// those that start closed.
// @retail 0x210df0
void machine_portals_initialize_for_bsp(void)
{
	memset(g_machine_portal_open_bits, 0xff, 0x40);
	machine_portals_assign_references();
	machine_portals_apply_initial_flags();
}

/* a queued line (g_vocalization_records, 0x54 bytes). type is the line and time the tick at which it starts;
   forced is set once the line has started; parent is the record of the line that it replies to. */
struct s_audio_priority_record
{
	short salt;
	short type;
	long object_index;
	byte unknown08[0x14 - 8];
	long time;
	byte unknown18[4];
	short duration;
	byte unknown1e[4];
	short priority;
	byte unknown24[0x40 - 0x24];
	bool forced;
	byte unknown41[3];
	long parent;
};

/* a line of the dialogue tag (0x60 bytes) */
struct s_audio_priority_definition
{
	byte unknown00[0x1a];
	short priority;
	byte unknown1c[0x60 - 0x1c];
};

struct s_audio_priority_table
{
	long count;
	s_audio_priority_definition *entries;
};

// Gets the lines of the dialogue tag that the globals tag names, or NULL when there is none.
PRIVATE inline s_audio_priority_table *audio_priority_table(void)
{
	s_audio_priority_table *result = NULL;
	byte *globals = (byte *)g_globals_tag;
	if (globals && *(long *)(globals + 0xc8) > 0)
	{
		long index = *(long *)(*(byte **)(globals + 0xcc) + 0x64);
		if (index != NONE)
			result = (s_audio_priority_table *)g_tag_instances[index & 0xffff].bytes;
	}
	return result;
}

// Moves a line that would start during an earlier one to 0.2 seconds after the end of that one, when their
// priorities and reply order require it. Lines that start within 2 ticks of each other count as simultaneous.
// A line below priority 11 never interrupts a line that its own speaker has already started.
// @retail 0x20f5a0
void vocalization_resolve_overlap(s_audio_priority_record *current, s_audio_priority_record const *previous)
{
	s_audio_priority_table *table = audio_priority_table();
	if (current->time >= previous->time && current->time < previous->time + previous->duration)
	{
		bool close = abs(current->time - previous->time) < 3;
		s_audio_priority_definition *definition = &table->entries[current->type];
		if ((previous->forced && previous->object_index == current->object_index && current->priority < 11) ||
			(definition->priority < previous->priority &&
			 (previous->forced || current->priority <= previous->priority || !close) &&
			 (previous->forced || current->priority != previous->priority || !close || current->parent == NONE || previous->parent != NONE)))
		{
			current->time = previous->time + previous->duration + real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
		}
	}
}

struct s_audio_queue;
extern s_audio_queue *g_vocalization_queues;
extern s_record_pool *g_vocalization_records;
long __declspec(noinline) ai_team_get_side(short team);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

struct s_audio_object_state
{
	byte unknown000[0x10a];
	byte unused0 : 2;
	byte blocked : 1;
	byte unused1 : 5;
};

/* the same flag as part of a word; it is set for a dead unit */
struct s_vocalization_unit_flags
{
	byte unknown000[0x10a];
	word unused0 : 2;
	word blocked : 1;
	word unused1 : 13;
};

// Tells whether a queued line may still start. It may not when dialogue is off, when it has waited longer
// than it may, when the speaker is dead, too alert for the line or created less than 3 seconds ago, or, for
// some event types, when its target is gone or dead. For a rejected line, expired tells whether the line
// carries a message that the listeners must still get.
// @retail 0x20f960
long vocalization_can_play_queued_line(long index, s_audio_priority_table *table, bool *expired)
{
	bool result = false;
	s_record_pool *records = g_vocalization_records;
	byte *record = records->data + (index & 0xffff) * 0x54;
	long time = g_game_time_globals->game_time;
	s_audio_priority_definition *definition = &table->entries[*(short *)(record + 2)];
	if (expired)
		*expired = false;
	if (*((byte *)g_ai_shared_state + 0x20) && *(short *)((byte *)g_ai_shared_state + 0x22) <= 0)
	{
		real seconds = g_game_time_globals->ticks_per_second * *(real *)((byte *)definition + 0x20);
		long ticks = real_to_long(seconds);
		long start = *(long *)(record + 0x10);
		if (time - start <= ticks)
		{
			byte *object = *(byte **)(g_object_headers->data + (*(long *)(record + 4) & 0xffff) * 12 + 8);
			result = true;
			if (TEST_FIELD_BIT(((s_vocalization_unit_flags *)object)->blocked))
			{
				result = false;
			}
			else
			{
				long actor_index = *(long *)(object + 0x12c);
				if (actor_index != NONE)
				{
					byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
					if (*(short *)(actor + 0x86) > *(short *)((byte *)definition + 0x16) ||
						time - *(long *)(actor + 0x4c) < g_game_time_globals->ticks_per_second * 3)
					{
						result = false;
					}
					else
					{
						short type = *(short *)(record + 0x24);
						if (type >= 0 && type < 200 && *(long *)(record + 0x28) != NONE)
						{
							switch (type)
							{
							case 138:
							case 142:
							case 150:
							case 159:
							case 194:
							case 196:
							case 198:
								{
									s_vocalization_unit_flags *target = (s_vocalization_unit_flags *)object_try_get(*(long *)(record + 0x28), NONE);
									if (!target || TEST_FIELD_BIT(target->blocked))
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
	if (!result && expired)
	{
		bool value = false;
		if (*(long *)(g_vocalization_records->data + (index & 0xffff) * 0x54 + 0x2c))
			value = true;
		*expired = value;
	}
	return result;
}

// Returns 0.5 if the unit also speaks the last line in its side's queue that starts before the new one would,
// otherwise 1, so that units take turns.
// @retail 0x20f1a0
real vocalization_get_repeat_weight(long object_index, short type)
{
	real result = 1.0f;
	s_audio_priority_table *table = audio_priority_table();
	if (table)
	{
		byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
		short team = *(short *)(object + 0x138);
		short side = (short)ai_team_get_side(team);
		byte *queue = (byte *)g_vocalization_queues + side * 0x7dc;
		long index = *(volatile long *)(queue + 0x7d0);
		long time = game_time_get_delayed_tick((byte const *)g_game_time_globals, *(real *)((byte *)&table->entries[type] + 0x24));
		long found = NONE;
		for (; index != NONE; )
		{
			byte *node = g_vocalization_records->data + (index & 0xffff) * 0x54;
			if (*(long *)(node + 0x14) > time)
				break;
			found = index;
			index = *(long *)(node + 0x50);
		}
		if (found != NONE && *(long *)(g_vocalization_records->data + (found & 0xffff) * 0x54 + 4) == object_index)
			result = 0.5f;
	}
	return result;
}

long ai_resolve_vehicle_parent(long object_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);

// Tells whether the first type entry of the object's tag has this name.
PRIVATE __forceinline bool audio_object_type_matches(byte *object, long type)
{
	byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
	return *(long *)(definition + 0x5c) > 0 && *(long *)(*(byte **)(definition + 0x60) + 4) == type;
}

// Tells whether an object is of the required type. A unit also matches through the vehicle it sits in and the
// weapon it holds. A match doubles the weight in scale.
// @retail 0x20c2f0
bool __stdcall vocalization_has_object_type(long object_index, long type, real *scale)
{
	bool result = false;
	if (object_index != NONE)
	{
		byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
		if (audio_object_type_matches(object, type))
			result = true;
		else if ((1 << *(byte *)(object + 0xaa)) & 3)
		{
			if (*(short *)(object + 0x1fc) != NONE)
			{
				long parent = *(long *)(object + 0x14);
				if (*(byte *)(g_object_headers->data + (parent & 0xffff) * 12 + 3) == 1)
				{
					long related = ai_resolve_vehicle_parent(parent);
					if (related != NONE)
					{
						byte *other = *(byte **)(g_object_headers->data + (related & 0xffff) * 12 + 8);
						if (audio_object_type_matches(other, type))
							result = true;
					}
				}
			}
			if (!result)
			{
				object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
				long weapon = unit_inventory_weapon_index(object_index, *(char *)(object + 0x212));
				if (weapon != NONE)
				{
					byte *other = *(byte **)(g_object_headers->data + (weapon & 0xffff) * 12 + 8);
					if (audio_object_type_matches(other, type))
						result = true;
				}
			}
		}
		if (result && scale)
			*scale *= 2.0f;
	}
	return result;
}

struct s_audio_weighted_entry
{
	byte unknown00[0x10];
	real weight;
};

static inline void vocalization_add_weight(real *sum, real value)
{
	*sum += value;
}

// Picks a candidate at random by weight and returns its index, or -1 without candidates. Those below 80
// percent of the highest weight get weight 0 and cannot be chosen.
// @retail 0x20f0a0
short vocalization_choose_weighted_candidate(s_audio_weighted_entry *entries, short count)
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
			if (entries[j].weight >= maximum * 0.8f)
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

struct s_header_view
{
	byte unknown00[8];
	byte *object;
};

#define OBJECT_FROM_INDEX(index) (((s_header_view *)g_object_headers->data)[(index) & 0xffff].object)

struct s_object;

/* A queued line as a node of its queue. flag marks it for release. */
struct s_node
{
	byte unknown00[4];
	long object_index;
	byte unknown08[0x40];
	byte flag;
	byte unknown49[7];
	long next;
};

/* The queue of one side (0x7dc bytes). It starts with the end times of the cooldowns, one for each line
   type. */
struct s_node_owner
{
	byte unknown00[0x7d0];
	long first;
	short count;
};

/* the dialogue state of a unit, which names the line that the unit is saying */
struct s_node_link
{
	byte unknown00[0x1c];
	long node_index;
};

struct s_node_object
{
	byte unknown00[0x342];
	short link_offset;
};

s_record_pool *g_vocalization_records;

#define NODE(index) ((s_node *)(g_vocalization_records->data + ((index) & 0xffff) * sizeof(s_node)))

// Takes the marked lines out of the queue and frees their records. A speaker that still names a freed record
// forgets it.
// @retail 0x20fe20
void vocalization_queue_release_marked(s_node_owner *owner)
{
	long *link = &owner->first;

	while (*link != NONE)
	{
		long node_index = *link;
		s_node *node = NODE(node_index);

		if (node->flag)
		{
			long next = node->next;

			s_node &linked = *NODE(*link);
			if (linked.object_index != NONE)
			{
				s_node_object *object = (s_node_object *)OBJECT_FROM_INDEX(linked.object_index);
				s_node_link *object_link = (s_node_link *)((byte *)object + object->link_offset);

				if (object_link->node_index == node_index)
				{
					object_link->node_index = NONE;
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

void vocalization_mark_chain_for_release(long node_index);

// The least time between the starts of two lines, 0.2 seconds, in ticks.
PRIVATE inline long audio_queue_delay(void)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * 0.2f);
}

// Puts a line into the queue by its start time and moves the lines behind it back where they would overlap.
// Lines that would start later than they allow are refused or removed, and so are replies to a line of their
// own side that would no longer follow it directly. After a player's death the queue takes only lines by or
// about the unit in filter. Returns whether the line was put in.
// @retail 0x20f6a0
bool vocalization_queue_insert(s_node_owner *owner, long node_index)
{
	bool result = false;
	byte *record = (byte *)NODE(node_index);
	long filter = *(long *)((byte *)owner + 0x7d8);
	if (filter == NONE || *(long *)(record + 4) == filter || *(long *)(record + 0x28) == filter)
	{
		long previous = NONE;
		long next = NONE;
		for (long index = owner->first; index != NONE; )
		{
			byte *other = (byte *)NODE(index);
			vocalization_resolve_overlap((s_audio_priority_record *)record, (s_audio_priority_record *)other);
			if (*(long *)(record + 0x14) <= *(long *)(other + 0x14))
			{
				next = index;
				break;
			}
			previous = index;
			index = *(long *)(other + 0x50);
		}
		if (*(long *)(record + 0x14) - *(long *)(record + 0x10) <= *(short *)(record + 0x1e) &&
			(!record[0xe] || *(long *)(record + 0x44) == NONE || *(long *)(record + 0x44) == previous))
		{
			s_node *before = previous == NONE ? NULL : NODE(previous);
			if (before)
				before->next = node_index;
			else
				owner->first = node_index;
			*(long *)(record + 0x50) = next;
			owner->count++;
			if (next != NONE)
			{
				byte *last = (byte *)NODE(node_index);
				do
				{
					byte *other = (byte *)NODE(next);
					long delay = audio_queue_delay();
					long time = *(long *)(other + 0x14);
					if (time < *(long *)(last + 0x14) + delay)
						time = *(long *)(last + 0x14) + audio_queue_delay();
					*(long *)(other + 0x14) = time;
					vocalization_resolve_overlap((s_audio_priority_record *)other, (s_audio_priority_record *)last);
					if (!other[0x48])
					{
						if (*(long *)(other + 0x14) - *(long *)(other + 0x10) > *(short *)(other + 0x1e) ||
							(other[0xe] && *(long *)(other + 0x44) != NONE && *(long *)(other + 0x44) != previous))
							vocalization_mark_chain_for_release(next);
						else
						{
							last = other;
							previous = next;
						}
					}
					next = *(long *)(other + 0x50);
				} while (next != NONE);
			}
			result = true;
		}
	}
	vocalization_queue_release_marked(owner);
	return result;
}

/* the pathfinding data of the loaded BSP (g_loaded_level_section), as far as objects have a part in it */
struct s_flags8
{
	byte flags;
	byte unknown01[7];
};

/* the sectors from lower to upper, which belong to the object node with index value */
struct s_pair_range
{
	dword unknown00;
	long lower;
	long upper;
	short value;
	short unknown0e;
};

/* The binding of one node: value is its index in g_path_node_bindings. The axis and side choose the order of
   the coordinates, as in g_projection_axis_order_table. */
struct s_pair_item
{
	short value;
	byte vertical_axis;
	byte projection_side;
};

/* the pathfinding of one placed object: its sectors, from lower to upper, and its nodes */
struct s_pair_entry
{
	dword has_node_bindings : 1;
	dword unknown : 31;
	long lower;
	long upper;
	long range_count;
	s_pair_range *ranges;
	long item_count;
	s_pair_item *items;
};

struct s_pair_table
{
	long count;
	s_flags8 *flags;
	byte unknown08[0x28];
	long entry_count;
	s_pair_entry *entries;
};

struct s_path_sector_tables_view
{
	byte unknown00[0xc4];
	long count;
	s_pair_table *table;
};

struct s_object_with_pair
{
	byte unknown00[0xaa];
	byte type;
	byte unknownab[0x130 - 0xab];
	short scenery_pathfinding_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_pathfinding_index;
};

/* An entry of g_path_node_bindings, which has 100: the object and node (index) that path points move with. */
struct s_output_entry
{
	long object_index;
	short unknown04;
	short index;
	byte unknown08[2];
	byte vertical_axis;
	byte projection_side;
	byte unknown0c[4];
};

s_output_entry *g_path_node_bindings;

// Fills in the bindings of the nodes of a placed machine or scenery object. The result is always false.
// @retail 0x2101d0
bool path_bind_object_nodes(s_pair_table *table, long object_index)
{
	s_object_with_pair *object = (s_object_with_pair *)OBJECT_FROM_INDEX(object_index);
	short value = NONE;

	if (object->type == 6)
	{
		value = object->scenery_pathfinding_index;
	}
	else if (object->type == 7)
	{
		value = object->machine_pathfinding_index;
	}

	if (value >= 0)
	{
		if (value < table->entry_count)
		{
			s_pair_entry *entry = &table->entries[value];

			if (TEST_FIELD_BIT(entry->has_node_bindings))
			{
				short i = 0;

				if (entry->item_count > 0)
				{
					do
					{
						s_pair_item *item = &entry->items[i];
						s_output_entry *output = &g_path_node_bindings[item->value];

						output->index = i;
						output->object_index = object_index;
						output->vertical_axis = item->vertical_axis;
						output->projection_side = item->projection_side;
						i++;
					}
					while (i < entry->item_count);

					return false;
				}
			}
		}

		return false;
	}

	return false;
}

// Returns the index in g_path_node_bindings of an object's node, or -1 if the node has none. Only the low
// byte of a, the node index, is used.
// @retail 0x210310
short path_get_object_node_index(long object_index, long a)
{
	short result = NONE;
	s_path_sector_tables_view *globals = (s_path_sector_tables_view *)g_loaded_level_section;

	if (globals->count > 0 && globals->table)
	{
		s_pair_table *table = globals->table;
		s_object_with_pair *object = (s_object_with_pair *)OBJECT_FROM_INDEX(object_index);
		short value = NONE;

		if (object->type == 6)
		{
			value = object->scenery_pathfinding_index;
		}
		else if (object->type == 7)
		{
			value = object->machine_pathfinding_index;
		}

		if (value >= 0 && value < table->entry_count)
		{
			s_pair_entry *entry = &table->entries[value];

			if (TEST_FIELD_BIT(entry->has_node_bindings) && a != NONE)
			{
				s_lookup lookup;

				if (lookup.initialize(object_index))
				{
					short i = (short)(a & 0xff);

					if (i >= 0 && i < entry->item_count)
					{
						result = entry->items[i].value;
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
inline short path_get_sector_node_index(long index)
{
	short result = NONE;
	s_path_sector_tables_view *globals = (s_path_sector_tables_view *)g_loaded_level_section;

	if (globals->count > 0 && globals->table)
	{
		s_pair_table *table = globals->table;

		if (index >= 0 && index < table->count)
		{
			if (table->flags[index].flags & 4)
			{
				short i;

				for (i = 0; i < table->entry_count; i++)
				{
					s_pair_entry *entry = &table->entries[i];

					if (TEST_FIELD_BIT(entry->has_node_bindings) && index >= entry->lower && index <= entry->upper)
					{
						short j;

						for (j = 0; j < entry->range_count; j++)
						{
							s_pair_range *range = &entry->ranges[j];

							if (index >= range->lower && index <= range->upper)
							{
								short value = range->value;

								if (value >= 0 && value < entry->item_count)
								{
									result = entry->items[value].value;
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

/* the inverse of g_projection_axis_order_table: for each axis and side, where each coordinate goes back to */
extern short const g_projection_inverse_axis_table[6][3] =
{
	{ 2, 1, 0 }, { 2, 0, 1 }, { 0, 2, 1 },
	{ 1, 2, 0 }, { 1, 0, 2 }, { 0, 1, 2 }
};

// Reorders a node's coordinates into the order of the pathfinding data. a is the axis and b the side.
// @retail 0x210d10
inline point3f *path_permute_node_axes(short a, byte b, real *in, point3f *out)
{
	long index = a * 2 + b;
	real z = in[g_projection_axis_order_table[index][2]];
	real y = in[g_projection_axis_order_table[index][1]];

	out->x = in[g_projection_axis_order_table[index][0]];
	out->y = y;
	out->z = z;
	return out;
}

// Puts coordinates of the pathfinding data back into the order of the object's node.
// @retail 0x210d60
inline point3f *path_restore_node_axes(short a, byte b, real *in, point3f *out)
{
	long index = a * 2 + b;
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
		s_output_entry *output = &g_path_node_bindings[output_index];

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_FROM_INDEX(output->object_index);
			short node_index = output->index;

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

/* a portal of the BSP; bit 3 of flags means that it starts closed */
struct s_match_node
{
	byte unknown00[0x18];
	byte flags;
	byte unknown19[0x24 - 0x19];
};

struct s_match_nodes
{
	byte unknown00[0x5c];
	long count;
	s_match_node *nodes;
};

// Closes the portals that the BSP marks to start closed.
// @retail 0x210e20
void machine_portals_apply_initial_flags(void)
{
	s_match_nodes *globals = (s_match_nodes *)g_loaded_level_section;
	long i;

	for (i = 0; i < globals->count; i++)
	{
		if (globals->nodes[i].flags & 8)
		{
			((dword *)g_machine_portal_open_bits)[i >> 5] &= ~(1 << (i & 0x1f));
		}
	}
}

struct s_object_with_values
{
	byte unknown00[0x1da];
	short first_portal_reference;
	short portal_reference_count;
};

// Takes away the portals of every machine.
// @retail 0x210e80
void machine_portals_clear_references(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, 0x80, 0);

	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		s_object_with_values *object = (s_object_with_values *)OBJECT_FROM_INDEX(state.iterator.object_index);

		object->first_portal_reference = NONE;
		object->portal_reference_count = 0;
	}
}

/* what identifies a placed object; index is its place in the scenario */
struct s_object_mapping_key
{
	long identifier;
	short index;
	byte type;
	byte source;
};

/* the portals that one placed machine controls */
struct s_object_mapping_entry
{
	s_object_mapping_key key;
	short first_portal_reference;
	short portal_reference_count;
};

struct s_object_mapping_block
{
	long count;
	s_object_mapping_entry *entries;
};

struct s_object_mapping_root
{
	byte unknown000[0x220];
	s_object_mapping_block *mappings;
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
// source 0 also the placement index.
// @retail 0x210f00
void machine_portals_assign_references(void)
{
	machine_portals_clear_references();
	s_object_mapping_block *mappings = ((s_object_mapping_root *)g_loaded_level_section)->mappings;
	for (long i = 0; i < mappings->count; i++)
	{
		s_object_mapping_entry *entry = &mappings->entries[i];
		struct
		{
			s_object *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, 0x80, 0);
		while ((state.object = object_advance_walk(&state.iterator)) != NULL)
		{
			s_mapped_object_view *object = (s_mapped_object_view *)OBJECT_FROM_INDEX(state.iterator.object_index);
			s_object_mapping_key const *key = &object->key;
			bool matches = true;
			matches &= entry->key.type == key->type;
			matches &= entry->key.source == key->source;
			matches &= entry->key.identifier == key->identifier;
			if (matches)
			{
				if (entry->key.source == 0)
					matches &= entry->key.index == key->index;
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

/* a wind source of the level; tag_index is its wind tag or NONE */
struct s_cell_source
{
	byte unknown00[0x50];
	long tag_index;
	vector3f direction;
	real scale;
	byte unknown64[0x88 - 0x64];
};

/* The part of the wind tag that particle_direction_cells_update reads. The angles are in radians. */
struct s_cell_tag
{
	real minimum_strength;
	real maximum_strength;
	real yaw_range;
	real vertical_angle_span;
};

struct s_cell_globals
{
	byte unknown00[0x84];
	long count;
	s_cell_source *sources;
};

void particle_direction_sample_noise(vector3f *out, real const *position, real scale, real time);

/* the part of the same tag that shapes the noise */
struct s_cell_effect_tag
{
	real unknown00[4];
	real noise_scale;
	real noise_period;
	real damping;
};

// Gets the wind of a source at a position: its direction mixed with noise. Bit 0 of flags keeps the direction
// at full strength under the noise, bit 1 applies the tag's damping. A source that is not active gives zero.
// @retail 0x211b70
void particle_direction_sample_cell(short index, real const *position, byte flags, vector3f *out)
{
	byte const *flags_reference = &flags;
	byte mode = *flags_reference;
	if (index >= 0 && index < g_particle_direction_cells.cell_field.cell_count)
	{
		s_cell *cell = &g_particle_direction_cells.cell_field.cells[index];
		if (cell->active)
		{
			s_cell_globals *globals = (s_cell_globals *)g_loaded_level_section;
			s_cell_effect_tag *tag = (s_cell_effect_tag *)g_tag_instances[globals->sources[index].tag_index & 0xffff].bytes;
			real noise_scale = 0.0f;
			if (!(mode & 1))
				noise_scale = tag->noise_scale;
			vector3f noise;
			particle_direction_sample_noise(&noise, position, tag->noise_scale * cell->interpolation, tag->noise_period);
			out->i = cell->direction.i * (1.0f - noise_scale) + noise.i;
			out->j = cell->direction.j * (1.0f - noise_scale) + noise.j;
			out->k = cell->direction.k * (1.0f - noise_scale) + noise.k;
			if (mode & 2)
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
bool particle_direction_sample_location(byte const *location, real const *position, byte flags, vector3f *out)
{
	short index = NONE;
	short cluster = *(short const *)(location + 4);
	if (cluster != NONE)
	{
		byte *clusters = *(byte **)((byte *)g_loaded_level_section + 0xa0);
		index = (word)*(short *)(clusters + cluster * 0xb0 + 0x76);
	}
	particle_direction_sample_cell((short)index, position, flags, out);
	return false;
}

// A step of 0.01 up or down at random.
static inline real random_step(void)
{
	return random_index(&g_random_seeds->seed, 2) ? 0.01f : -0.01f;
}

static inline real pin_real(real x, real lower, real upper)
{
	return x < lower ? lower : (x > upper ? upper : x);
}

vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

// Advances the wind by one update: moves the noise on and lets the strength, yaw and pitch of each source
// wander by a small random step within the limits of its tag.
// @retail 0x2118c0
void particle_direction_cells_update(void)
{
	s_cell_globals *globals = (s_cell_globals *)g_loaded_level_section;
	short i;

	g_particle_direction_cells.cell_field.tick++;

	for (i = 0; i < globals->count; i++)
	{
		s_cell_source *source = &globals->sources[i];
		s_cell *cell = &g_particle_direction_cells.cell_field.cells[i];

		if (source->tag_index != NONE)
		{
			s_cell_tag *tag = (s_cell_tag *)g_tag_instances[source->tag_index & 0xffff].bytes;
			vector3f const &direction = source->direction;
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
			angles.j += tag->vertical_angle_span * cell->pitch_variation * 0.5f;

			direction_from_angles(&cell->direction, angles.i + cell->yaw_variation * tag->yaw_range * 0.5f, angles.j);

			scale = source->scale * cell->interpolation;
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

	g_particle_direction_cells.cell_field.cell_count = (short)globals->count;
}

/* Fills the noise table, which has three bands of eight rows with eight samples each. Sample 0 of a row is a
   random direction. Samples 1 to 7 lie on a cubic curve through sample 0 of the row before, the row itself
   and the two rows after it, wrapping round within the band, so that the noise runs smoothly from row to row.
   The row numbers go through a reference to match the original's code. */
// @retail 0x211cc0
void particle_direction_initialize_noise(void)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	short k = 0;
	short m;
	short b;

	do
	{
		b = 0;

		do
		{
			*seed = *seed * 0x19660d + 0x3c6ef35f;
			g_particle_direction_cells.cell_field.noise[b * 8 + k][0] = g_random_unit_vector_table[(short)(((*seed >> 16) * 0x402) >> 16)];
			b++;
		}
		while (b < 3);

		k++;
	}
	while (k < 8);

	k = 0;

	do
	{
		word w0 = (word)((k - 1) & 7);
		word w2 = (word)((k + 1) & 7);
		word w3 = (word)((k + 2) & 7);

		m = 1;

		do
		{
			real t = (real)m * 0.125f + (real)k;

			b = 0;

			do
			{
				real previous = (real)(k - 1);
				long row = b * 8;
				long knot;
				long &knot_row = knot;

				knot_row = w3;
				knot_row += row;
				long row3 = knot_row;
				knot_row = w2;
				knot_row += row;
				long row2 = knot_row;
				knot_row = w0;
				knot_row += row;

				vector3f *p3 = g_particle_direction_cells.cell_field.noise[row3];
				vector3f *p2 = g_particle_direction_cells.cell_field.noise[row2];
				vector3f *p1 = &g_particle_direction_cells.cell_field.noise[b * 8 + k][0];
				vector3f *p0 = g_particle_direction_cells.cell_field.noise[knot_row];
				vector3f *out = &g_particle_direction_cells.cell_field.noise[b * 8 + k][m];
				real ta = t - (previous + 2.0f);
				real tb = t - (previous + 1.0f);
				real tc = t - previous;
				long i;

				for (i = 0; i < 3; i++)
				{
					real third_difference = p3->n[i];
					real second_difference = p2->n[i];
					real first_difference = p1->n[i];
					real first_value = p0->n[i];

					/* turn the four samples into forward differences */
					third_difference -= second_difference;
					second_difference -= first_difference;
					first_difference -= first_value;
					third_difference -= second_difference;
					second_difference -= first_difference;
					third_difference -= second_difference;
					out->n[i] = ((third_difference * ta * (1.0f / 3.0f) + second_difference) * tb * 0.5f + first_difference) * tc + first_value;
				}

				b++;
			}
			while (b < 3);

			m++;
		}
		while (m < 8);

		k++;
	}
	while (k < 8);
}

/* Adds up one vector from each band of the noise table and scales the sum by a third of scale. The tick, the
   band's frequency, time and one coordinate of the position choose the vector. Adding 2 to the power of 23
   to a real leaves its rounded value in the low bits, which are used as the index. */
// @retail 0x211fd0
void particle_direction_sample_noise(vector3f *out, real const *position, real scale, real time)
{
	real frequencies[3] = { 0.1f, 0.2f, 0.07f };
	short i;

	*out = *g_real_math_zero_vector3d;
	scale *= 1.0f / 3.0f;

	for (i = 0; i < 3; i++)
	{
		real value = ((real)g_particle_direction_cells.cell_field.tick * frequencies[i] * time + position[i]) * 8.0f;
		short index;

		*(dword *)&value &= 0x7fffffff;
		value += 8388608.0f;
		index = *(dword *)&value & 0x3f;

		out->i += g_particle_direction_cells.cell_field.noise[i * 8][index].i;
		out->j += g_particle_direction_cells.cell_field.noise[i * 8][index].j;
		out->k += g_particle_direction_cells.cell_field.noise[i * 8][index].k;
	}

	out->i *= scale;
	out->j *= scale;
	out->k *= scale;
}

// Evaluates the cubic curve through four points. a is the parameter at the first point, b the step of the
// parameter from point to point, and c the parameter to evaluate at.
// @retail 0x212100
void point3d_interpolate_cubic(point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real a, real b, real c)
{
	long i;

	for (i = 0; i < 3; i++)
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
		out->n[i] = ((x3 * (c - (b * 2.0f + a)) / (b * 3.0f) + x2) * (c - (a + b)) / (b * 2.0f) + x1) * (1.0f / b) * (c - a) + x0;
	}
}

// Returns the squared distance between two path points. They are changed to the world only if their nodes
// differ.
// @retail 0x210a30
real path_point_distance_squared(s_path_node_position const *a, s_path_node_position const *b)
{
	real distance_squared;

	if (a->output_index == b->output_index)
	{
		vector3f v;
		vector3d_from_points3d(&a->point, &b->point, &v);
		distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
	}
	else
	{
		vector3f v;
		point3f pa;
		point3f pb;

		path_point_get_world_position(a, &pa);
		path_point_get_world_position(b, &pb);
		vector3d_from_points3d(&pa, &pb, &v);
		distance_squared = (v.j * v.j + v.k * v.k) + v.i * v.i;
	}

	return distance_squared;
}

// Returns the squared distance from a path point to a world position.
// @retail 0x210b60
inline real path_point_world_distance_squared(s_path_node_position const *a, point3f const *b)
{
	real distance_squared;

	if (a->output_index == NONE)
	{
		vector3f v;
		vector3d_from_points3d(&a->point, b, &v);
		distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
	}
	else
	{
		point3f point;
		vector3f v;

		path_point_get_world_position(a, &point);
		vector3d_from_points3d(&point, b, &v);
		distance_squared = (v.j * v.j + v.k * v.k) + v.i * v.i;
	}

	return distance_squared;
}

static inline real node_point_magnitude3d(vector3f const *v)
{
	return (real)sqrt(v->j * v->j + (v->i * v->i + v->k * v->k));
}

// Converts a vector that is relative to an object node into the world, as path_node_point_to_world does for a
// point.
// @retail 0x2105b0
bool path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out)
{
	bool success = false;

	if (output_index != NONE)
	{
		s_output_entry *output = &g_path_node_bindings[output_index];

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_FROM_INDEX(output->object_index);
			short node_index = output->index;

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
		s_output_entry *output = &g_path_node_bindings[output_index];

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_FROM_INDEX(output->object_index);
			short node_index = output->index;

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
		s_output_entry *output = &g_path_node_bindings[output_index];

		if (output->object_index != NONE)
		{
			s_node_matrix_object *object = (s_node_matrix_object *)OBJECT_FROM_INDEX(output->object_index);
			short node_index = output->index;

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
real path_point_distance(s_path_node_position const *a, s_path_node_position const *b)
{
	real distance_squared;

	if (a->output_index == b->output_index)
	{
		vector3f v;
		vector3d_from_points3d(&a->point, &b->point, &v);
		distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
	}
	else
	{
		vector3f v;
		point3f pa;
		point3f pb;

		path_point_get_world_position(a, &pa);
		path_point_get_world_position(b, &pb);
		vector3d_from_points3d(&pa, &pb, &v);
		distance_squared = (v.j * v.j + v.k * v.k) + v.i * v.i;
	}

	return (real)sqrt(distance_squared);
}

// Returns the distance from a path point to a world position.
// @retail 0x210ac0
real path_point_world_distance(s_path_node_position const *a, point3f const *b)
{
	real distance_squared;

	if (a->output_index == NONE)
	{
		vector3f v;
		vector3d_from_points3d(&a->point, b, &v);
		distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
	}
	else
	{
		point3f point;
		vector3f v;
		path_point_get_world_position(a, &point);
		vector3d_from_points3d(&point, b, &v);
		distance_squared = (v.i * v.i + v.k * v.k) + v.j * v.j;
	}

	return (real)sqrt(distance_squared);
}

// Gets the vector in the world from the first path point to the second.
// @retail 0x210be0
void path_point_vector_between(s_path_node_position const *a, s_path_node_position const *b, vector3f *out)
{
	if (a->output_index == b->output_index)
	{
		vector3d_from_points3d(&a->point, &b->point, out);
		if (a->output_index != NONE)
			path_node_vector_to_world(a->output_index, out, out);
	}
	else
	{
		point3f pa;
		point3f pb;

		path_point_get_world_position(a, &pa);
		path_point_get_world_position(b, &pb);
		vector3d_from_points3d(&pa, &pb, out);
	}
}

// Gets the vector in the world from a world position to a path point.
// @retail 0x210c90
void path_point_vector_from_world(point3f const *b, s_path_node_position const *a, vector3f *out)
{
	if (a->output_index == NONE)
	{
		vector3d_from_points3d(b, &a->point, out);
	}
	else
	{
		point3f point;

		path_point_get_world_position(a, &point);
		vector3d_from_points3d(b, &point, out);
	}
}

struct s_path_object_counts;
long path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

// Clears the node bindings and rebuilds them from the placed objects in the new BSP.
// @retail 0x210280
void path_rebuild_node_bindings(void)
{
    long objects[2000];
    long count = path_collect_placed_objects((s_path_object_counts *)g_scenario, objects, 2000);
    s_pair_table *table = NULL;
    s_path_sector_tables_view *globals = (s_path_sector_tables_view *)g_loaded_level_section;
    if (globals->count > 0)
        table = globals->table;
    for (long i = 0; i < 100; i++)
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

point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *vector);
long actor_resolve_object_prop(long object_index, long actor_index, bool create);

/* moves the iterator to the next player and returns it, or NULL after the last */
static __forceinline byte *vocalization_next_player(s_data_datum_iterator *iterator)
{
    s_record_pool *data = iterator->data;
    long index = record_pool_get_next_used_index(data, iterator->index + 1);
    byte *result;

    if (index != NONE)
    {
        result = data->data + data->size * index;
        iterator->index = index;
        iterator->datum_index = (*(short *)result << 16) | index;
    }
    else
    {
        iterator->index = data->maximum_count;
        iterator->datum_index = NONE;
        result = 0;
    }
    iterator->datum = result;
    return result;
}

static inline real vocalization_clamp_weight_factor(real value, real lower, real upper)
{
    return value < lower ? lower : value > upper ? upper : value;
}

// Rates how well the players will hear this unit speak and keeps the best result on the actor until it is
// cleared. The result is 0 when the unit is more than 8 units from every player, otherwise 0.7 to 1: more for
// a unit that is close, in front of the player and aware of the player. Without players it is 1.
// @retail 0x20e190
real vocalization_get_player_weight(long object_index)
{
    real result = 0.0f;
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    long actor_index = *(long *)(object + 0x12c);
    if (actor_index != NONE)
    {
        byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
        if (actor[0x2e0])
            return *(real *)(actor + 0x2e4);
        real maximum = 0.0f;
        bool found = false;
        s_data_datum_iterator iterator;
        iterator.data = g_player_records;
        iterator.datum_index = NONE;
        iterator.index = NONE;
        for (;;)
        {
            byte *player = vocalization_next_player(&iterator);
            if (!player)
                break;
            long unit_index = *(long *)(player + 0x2c);
            if (unit_index != NONE)
            {
                real weight = 0.0f;
                found = true;
                point3f position;
                object_get_world_position(unit_index, &position);
                point3f *actor_position = (point3f *)(actor + 0x238);
                real x = position.x - actor_position->x;
                real y = position.y - actor_position->y;
                real z = position.z - actor_position->z;
                real squared = z * z + y * y + x * x;
                if (squared > 64.0f)
                    result = 0.0f;
                else
                {
                    vector3f forward = *(vector3f *)(*(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8) + 0x168);
                    vector3f direction;
                    direction.i = actor_position->x - position.x;
                    direction.j = actor_position->y - position.y;
                    direction.k = actor_position->z - position.z;
                    if (vector3f_normalize_get_length(&direction) > 0.0f)
                    {
                        weight = 1.0f - squared * 0.015625f;
                        real dot = forward.k * direction.k + forward.j * direction.j + forward.i * direction.i;
                        if (dot < 0.0f)
                        {
                            weight = (vocalization_clamp_weight_factor(dot + 1.0f, 0.0f, 1.0f) + 1.0f) * weight * 0.5f;
                        }
                        long reference_index = actor_resolve_object_prop(unit_index, *(long *)(object + 0x12c), false);
                        if (reference_index != NONE && (signed char)g_prop_references->data[(reference_index & 0xffff) * 0x3c + 0x27] < 1)
                            weight *= 0.5f;
                    }
                    result = weight * 0.3f + 0.7f;
                }
            }
            if (result > maximum)
                maximum = result;
        }
        if (!found)
            maximum = 1.0f;
        result = maximum;
        *(real *)(actor + 0x2e4) = result;
        actor[0x2e0] = true;
    }
    return result;
}

/* the animations that go with a line, by the animation number of its definition; 0 is none */
extern long const g_vocalization_animation_table[12] =
{
    0, 0x0900077e, 0x05000768, 0x0e00002a, 0x0d00002b, 0x05000769,
    0x0500076a, 0x0500076b, 0x0400076c, 0x0400076d, 0x0700076e, 0x0800076f
};

bool actor_extend_movement_pause(long actor_index, short value);
bool actor_request_animation(long actor_index, long animation, long const *target);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
long game_time_seconds_to_ticks(real seconds);
void actor_blend_dialogue_animation(long actor_index, short channel, short value);

PRIVATE inline long audio_response_ticks(real seconds)
{
    return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Makes the speaker act out a line that starts: it looks at the target until a second after the line, stands
// still for the time that the line asks for, as the target does, and makes the gesture of the line. target
// points to the context of the line, whose second long is the target object. A gesture that points at someone
// waits until the speaker has turned to the target; without a target it is made at once.
// @retail 0x20d220
void vocalization_on_playback_start(long record_index, long object_index, short type, long const *target)
{
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    byte *other = NULL;
    byte *actor = NULL;
    byte *record = NULL;
    long target_index = target[1];
    if (target_index != NONE)
        other = (byte *)object_try_get(target_index, NONE);
    if (record_index != NONE)
        record = g_vocalization_records->data + (record_index & 0xffff) * 0x54;
    long actor_index = *(long *)(object + 0x12c);
    if (actor_index != NONE)
        actor = g_actors->data + (actor_index & 0xffff) * 0x888;
    if (other && actor && target_index != object_index)
    {
        real seconds = 1.5f;
        if (record)
            seconds = *(short *)(record + 0x1c) * g_game_time_globals->rate + 1.0f;
        if (*(short *)(actor + 0x684) <= 0)
        {
            *(short *)(actor + 0x686) = (short)audio_response_ticks(seconds);
            *(short *)(actor + 0x688) = 6;
            *(long *)(actor + 0x68c) = target[1];
            *(short *)(actor + 0x684) = 0;
        }
    }
    if (type != NONE)
    {
        s_audio_priority_table *table = audio_priority_table();
        if (table)
        {
            byte *definition = (byte *)&table->entries[type];
            if (actor && *(real *)(definition + 0x38) > 0.0f)
                actor_extend_movement_pause(*(long *)(object + 0x12c), (short)audio_response_ticks(*(real *)(definition + 0x38)));
            if (*(real *)(definition + 0x3c) > 0.0f && other &&
                ((1 << other[0xaa]) & 3) && *(long *)(other + 0x12c) != NONE)
            {
                long delay = game_time_seconds_to_ticks(*(real *)(definition + 0x3c));
                actor_extend_movement_pause(*(long *)(other + 0x12c), (short)delay);
            }
            if (actor && !unit_animation_blocks_new_action(object_index))
            {
                short animation = *(short *)(definition + 0x18);
                if (animation >= 0 && animation < 12)
                {
                    switch (animation)
                    {
                    case 1: case 3: case 4: case 5: case 6: case 7: case 9: case 10:
                        if (other)
                        {
                            if (*(short *)(actor + 0x684) <= 1)
                            {
                                *(short *)(actor + 0x686) = (short)audio_response_ticks(2.0f);
                                *(short *)(actor + 0x688) = 6;
                                *(long *)(actor + 0x68c) = target[1];
                                *(short *)(actor + 0x684) = 1;
                            }
                            *(long *)(actor + 0x6c8) = g_vocalization_animation_table[*(short *)(definition + 0x18)];
                            *(bool *)(actor + 0x6cc) = true;
                            break;
                        }
                    case 2: case 8: case 11:
                        actor_request_animation(*(long *)(object + 0x12c), g_vocalization_animation_table[animation], NULL);
                        break;
                    }
                }
            }
            if (record && actor)
            {
                *(short *)(actor + 0x620) = *(short *)(record + 0x1c) / 2;
                short channel = *(short *)(definition + 0x40);
                if (channel > 0)
                    actor_blend_dialogue_animation(*(long *)(object + 0x12c), channel - 1,
                        g_game_time_globals->ticks_per_second + *(short *)(record + 0x1c));
            }
        }
    }
}

struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;
bool bit_vector_has_bit(dword const *flags, long bit);
bool game_engine_is_opposing_team(short a, short b);
short actor_behavior_find_level(long owner_index, short type);
dword actor_behavior_get_state_mask(long owner_index);
long unit_dialogue_get_name(long unit_index);
bool unit_dialogue_find_sound(long unit_index, short entry_index, long *tag_index);
long actor_find_known_prop(long actor_index, long object_index);
real ai_get_threat_threshold(short index);
short actor_get_default_variant_index(long actor_index);
struct s_squad_definition_entry;
struct s_squad_definition_view;
s_squad_definition_entry *squad_get_order_definition(s_squad_definition_view const *squad);

// Tells whether the unit's actor perceives the object now or lost it only a moment ago.
PRIVATE __forceinline bool audio_target_is_known(byte *unit, long object_index)
{
    if (object_index != NONE)
    {
        long index = actor_find_known_prop(*(long *)(unit + 0x12c), object_index);
        if (index != NONE)
        {
            s_prop_node_view *node = prop_node_get(index);
            if (node->state >= 1 && node->state <= 2)
                return true;
        }
    }
    return false;
}

// Tells whether the object is the actor's current target.
PRIVATE __forceinline bool audio_target_is_current(byte *actor, long object_index)
{
    if (object_index != NONE)
    {
        long index = *(long *)(actor + 0x338);
        if (index != NONE)
            return prop_node_get(index)->object_index == object_index;
    }
    return false;
}

// Tells whether a unit can speak the line that a rule asks for, and gives the line type, sound and weight.
// target_index is the unit that the event is about, source_index the other object in it, and previous_index
// the line that is replied to; a unit with the same voice as the speaker of that line cannot reply. While a
// line type is in its cooldown or has no sound for the unit, the parent type is tried with 0.8 of the
// weight. Players never speak here. The chance to stay silent is at +0x48 of the line, or at +0x44 if a
// player is part of the event.
//
// Offsets in the rule: +2 line type, +0xa conditions, +0x18 least threat, +0x1a character variant, +0x3c
// the alert states and seats in which the speaker may be. The conditions are 1 the speaker knows of the
// target, 2 it knows of the source, 4 it is a friend of the players or has others in its clump, 8 its
// target is the target, 0x10 its target is the source, 0x20 the source is a player (friends of the players
// need not meet this), 0x40 it is searching, 0x80 bit 4 of its squad's order is set, 0x100 the source is a
// player of the kind (+0x88) that goes with its team, any player for team 1. The threat is compared without
// a check that the speaker has an actor.
// @retail 0x20d8c0
short vocalization_evaluate_speaker(long source_index, s_audio_priority_table *table, byte const *request,
    long object_index, long target_index, long previous_index, long *tag_index, real *weight)
{
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    byte *actor = NULL;
    byte *source = NULL;
    short type = *(short const *)(request + 2);
    bool eligible = true;
    real scale = 1.0f;
    long source_unit_index = NONE;
    bool found = false;
    real result_weight;
    long tag;
    byte *target = NULL;
    if (target_index != NONE)
        target = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
    if (source_index != NONE)
    {
        byte *candidate = *(byte **)(g_object_headers->data + (source_index & 0xffff) * 12 + 8);
        if ((1 << candidate[0xaa]) & 3)
        {
            source_unit_index = source_index;
            source = candidate;
        }
    }
    if (type >= 0 && type < table->count)
    {
        byte *definition = (byte *)&table->entries[type];
        short priority = *(short *)(definition + 0xa);
        long time = g_game_time_globals->game_time;
        short team = *(short *)(object + 0x138);
        byte *queue = (byte *)g_vocalization_queues + (short)ai_team_get_side(team) * 0x7dc;
        long actor_index = *(long *)(object + 0x12c);
        if (actor_index != NONE)
        {
            actor = g_actors->data + (actor_index & 0xffff) * 0x888;
            if (actor && (actor[0x223] ||
                ((actor[0x225] || actor_behavior_find_level(actor_index, 0x38) != NONE) && priority < 13)))
                eligible = false;
        }
        if ((bool)((*(dword *)(object + 0x134) >> 3) & 1))
            eligible = false;
        if ((object[0xaa] || object[0x39d] <= 0) && eligible &&
            (previous_index == NONE || unit_dialogue_get_name(object_index) !=
             *(long *)(g_vocalization_records->data + (previous_index & 0xffff) * 0x54 + 0x4c)))
        {
            if (actor)
            {
                dword mask = actor_behavior_get_state_mask(actor_index);
                if ((*(dword const *)(request + 0x3c) & mask) != mask)
                {
                    type = NONE;
                    eligible = false;
                }
                else
                {
                    long action = *(long *)(actor + 0x858);
                    if (action != NONE)
                        eligible = *(bool *)(g_command_scripts->data + (action & 0xffff) * 0xd4 + 0x82);
                }
            }
            if (eligible)
            {
                if ((request[0xa] & 1) && object_index != target_index && actor &&
                    !audio_target_is_known(object, target_index))
                {
                    type = NONE;
                    eligible = false;
                }
                else if ((request[0xa] & 2) && object_index != source_unit_index && actor &&
                    !audio_target_is_known(object, source_unit_index))
                {
                    type = NONE;
                    eligible = false;
                }
                else
                {
                    bool friendly_required = (bool)((((dword)*(short const *)(request + 0xa)) >> 2) & 1);
                    bool friendly = false;
                    if (!team_is_enemy(*(short *)(object + 0x138), 1))
                        friendly = true;
                    else if (actor && *(long *)(actor + 0x7c) != NONE &&
                        element_502420_get(*(long *)(actor + 0x7c))->member_count > 1)
                        friendly = true;
                    if (friendly_required)
                    {
                        if (!friendly)
                        {
                            type = NONE;
                            eligible = false;
                        }
                    }
                    else if (friendly)
                        scale = 0.6f;
                }
            }
            if (eligible)
            {
                word flags = *(word const *)(request + 0xa);
                if ((flags & 8) && actor)
                {
                    if (!audio_target_is_current(actor, target_index))
                    {
                        type = NONE;
                        eligible = false;
                    }
                    else
                        scale *= 1.1f;
                }
                if (eligible && (flags & 0x10) && actor)
                {
                    if (!audio_target_is_current(actor, source_unit_index))
                    {
                        type = NONE;
                        eligible = false;
                    }
                    else
                        scale *= 1.1f;
                }
                if (eligible && (flags & 0x20) && (!source || *(long *)(source + 0x13c) == NONE) &&
                    team_is_enemy(*(short *)(object + 0x138), 1))
                    eligible = false;
            }
            if (eligible)
            {
                word flags = *(word const *)(request + 0xa);
                if (flags & 0x40)
                {
                    if (actor)
                    {
                        if (actor_behavior_find_level(*(long *)(object + 0x12c), 0x22) == NONE &&
                            actor_behavior_find_level(*(long *)(object + 0x12c), 0x1b) == NONE)
                            eligible = false;
                    }
                    else
                        eligible = false;
                }
                if (eligible && (flags & 0x80))
                {
                    eligible = false;
                    if (actor && *(long *)(actor + 0x30) != NONE)
                    {
                        byte *squad = g_squads->data + (*(long *)(actor + 0x30) & 0xffff) * 0x98;
                        byte *squad_entry = (byte *)squad_get_order_definition((s_squad_definition_view const *)squad);
                        if (squad_entry)
                            eligible = (bool)((*(dword *)(squad_entry + 0x24) >> 4) & 1);
                    }
                    else
                        eligible = false;
                }
                if (eligible && (flags & 0x100))
                {
                    eligible = false;
                    if (source && *(long *)(source + 0x13c) != NONE)
                    {
                        if (*(short *)(object + 0x138) == 1)
                            eligible = true;
                        else if (!team_is_enemy(*(short *)(object + 0x138), 1))
                        {
                            byte *player = g_player_records->data + (*(long *)(source + 0x13c) & 0xffff) * 0x21c;
                            switch (*(short *)(object + 0x138))
                            {
                            case 2: eligible = player[0x88] == 0; break;
                            case 3: case 7: eligible = player[0x88] == 1; break;
                            default: eligible = false; break;
                            }
                        }
                    }
                }
            }
            if (eligible)
            {
                if (*(short const *)(request + 0x18) > 0 &&
                    ai_get_threat_threshold(*(short const *)(request + 0x18)) > *(real *)(actor + 0x3d8))
                {
                    type = NONE;
                    eligible = false;
                }
                else if (actor)
                {
                    short current = actor_get_default_variant_index(*(long *)(object + 0x12c));
                    short required = *(short const *)(request + 0x1a);
                    if (required != current)
                    {
                        if (!required)
                            scale *= 0.6f;
                        else
                        {
                            type = NONE;
                            eligible = false;
                        }
                    }
                }
                else if (*(short const *)(request + 0x1a))
                {
                    type = NONE;
                    eligible = false;
                }
            }
            actor_index = *(long *)(object + 0x12c);
            if (actor_index != NONE &&
                *(short *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 0x86) > *(short *)(definition + 0x16))
                type = NONE;
            else if (eligible)
            {
                result_weight = vocalization_get_repeat_weight(object_index, type) * scale;
                if (*(long *)(object + 0x13c) != NONE)
                    type = NONE;
                else
                {
                    real probability = *(real *)(definition + 0x48);
                    if ((target && *(long *)(target + 0x13c) != NONE) ||
                        (source && *(long *)(source + 0x13c) != NONE))
                        probability = *(real *)(definition + 0x44);
                    dword random = random_next(&g_random_seeds->deterministic_seed);
                    if (!(probability > (real)random * (1.0f / 65535.0f)))
                    {
                        while (type != NONE && definition)
                        {
                            tag = NONE;
                            if (((long *)queue)[type] <= time && unit_dialogue_find_sound(object_index, type, &tag))
                            {
                                found = true;
                                break;
                            }
                            type = *(short *)(definition + 8);
                            result_weight *= 0.8f;
                            if (type != NONE)
                                definition = (byte *)&table->entries[type];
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

#include "ai_script_commands.h"

// This function and the five after it each search one set of units for the one that is best suited to speak
// the line of a rule. The score is the weight of the line times vocalization_get_player_weight, and these
// two come back in weight and distance_weight. The result is the unit, or -1 when nobody can speak. This
// one searches a squad or group.
// @retail 0x20e460
long vocalization_choose_group_speaker(long ai_index, s_audio_priority_table *table, byte const *request,
    long previous_index, long *tag_index, short *type, real *weight, real *distance_weight)
{
    real best = 0.0f;
    long chosen_tag = NONE;
    long chosen_type = NONE;
    long chosen = NONE;
    real chosen_weight = 0.0f;
    real chosen_distance = 0.0f;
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
                real distance = vocalization_get_player_weight(actor->unit_index);
                real score = distance * candidate_weight;
                if (score > best)
                {
                    best = score;
                    chosen_weight = candidate_weight;
                    chosen_distance = distance;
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
    *distance_weight = chosen_distance;
    return chosen;
}

// Gets the actor at index and moves the index to the next one of its clump. Returns false at the end.
static inline bool vocalization_next_clump_actor(long *index, byte **actor)
{
    if (*index == NONE)
        return false;
    *actor = g_actors->data + (*index & 0xffff) * 0x888;
    *index = *(long *)(*actor + 0x80);
    return true;
}

// Chooses the best speaker in the clump of the target's actor.
// @retail 0x20eeb0
long vocalization_choose_clump_speaker(s_audio_priority_table *table, byte const *request, long target_index,
    long source_index, long previous_index, long *tag_index, short *type, real *weight, real *distance_weight)
{
    long chosen = NONE;
    real best = 0.0f;
    real chosen_weight = 0.0f;
    real chosen_distance = 0.0f;
    short chosen_type = NONE;
    long chosen_tag = NONE;
    if (target_index != NONE)
    {
        byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
        long actor_index = *(long *)(object + 0x12c);
        if (actor_index != NONE)
        {
            byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
            long clump_index = *(long *)(actor + 0x7c);
            if (clump_index != NONE)
            {
                long index = *(long *)(g_clumps->data + (clump_index & 0xffff) * 0x50 + 0x18);
                while (vocalization_next_clump_actor(&index, &actor))
                {
                    long unit_index = *(long *)(actor + 0x18);
                    if (unit_index != NONE)
                    {
                        real candidate_weight;
                        long tag;
                        short candidate = vocalization_evaluate_speaker(source_index, table, request, unit_index,
                            target_index, previous_index, &tag, &candidate_weight);
                        if (candidate != NONE && candidate_weight > 0.0f)
                        {
                            real distance = vocalization_get_player_weight(*(long *)(actor + 0x18));
                            real score = distance * candidate_weight;
                            if (score > best)
                            {
                                best = score;
                                chosen_weight = candidate_weight;
                                chosen_distance = distance;
                                chosen_type = candidate;
                                chosen_tag = tag;
                                chosen = *(long *)(actor + 0x18);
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
    *distance_weight = chosen_distance;
    return chosen;
}

#include "ai_actor_traversal.h"
bool game_is_team_hostile(short team_a, short team_b);

// Chooses the best speaker among all actors whose team is hostile to that of the group's first actor.
// @retail 0x20e580
long vocalization_choose_enemy_speaker(long ai_index, s_audio_priority_table *table, byte const *request,
    long previous_index, long *tag_index, short *type, real *weight, real *distance_weight)
{
    real best = 0.0f;
    long chosen = NONE;
    long chosen_tag = NONE;
    long chosen_type = NONE;
    real chosen_weight = 0.0f;
    real chosen_distance = 0.0f;
    struct
    {
        s_actor_iterator motion_sample;
        s_ai_actor_iterator group_iterator;
    } iterators;
    ai_actor_iterator_new(ai_index, &iterators.group_iterator);
    s_actor_datum *first = ai_actor_iterator_next(&iterators.group_iterator);
    if (first)
    {
        
        actor_iterator_initialize(&iterators.motion_sample, true);
        short team = *(short *)((byte *)first + 0x24);
        s_actor_datum *actor;
        while ((actor = (s_actor_datum *)actor_iterator_advance(&iterators.motion_sample)) != NULL)
        {
            short candidate_team = *(short *)((byte *)actor + 0x24);
            if (team == candidate_team || !game_is_team_hostile(team, candidate_team))
                continue;
        long tag = NONE;
        real candidate_weight = 0.0f;
        if (actor->unit_index != NONE)
        {
            short candidate = vocalization_evaluate_speaker(NONE, table, request, actor->unit_index,
                NONE, previous_index, &tag, &candidate_weight);
            if (candidate != NONE && candidate_weight > 0.0f)
            {
                real distance = vocalization_get_player_weight(actor->unit_index);
                real score = distance * candidate_weight;
                if (score > best)
                {
                    best = score;
                    chosen_weight = candidate_weight;
                    chosen_distance = distance;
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
    *distance_weight = chosen_distance;
    return chosen;
}

#include "units.h"
#include "slot_owner.h"
long vehicle_get_outermost(long object_index);
bool actor_can_follow_type(long actor_index, long other_actor_index);

// Chooses the best speaker among the AI units that sit in the target's vehicle and are not hostile to the
// target, except for the target and the source themselves. The union for the seat count and the weight is
// written this way to match the original's code.
// @retail 0x20ea60
long vocalization_choose_vehicle_speaker(s_audio_priority_table *table, byte const *request, long target_index,
    long source_index, long previous_index, long *tag_index, short *type, real *weight, real *distance_weight)
{
    byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
    long chosen = NONE;
    real best = 0.0f;
    real chosen_weight = 0.0f;
    real chosen_distance = 0.0f;
    short chosen_type = NONE;
    long chosen_tag = NONE;
    long parent = *(long *)(object + 0x14);
    if (parent != NONE && *(short *)(object + 0x1fc) != NONE &&
        g_object_headers->data[(parent & 0xffff) * 12 + 3] == 1)
    {
        s_object_seat seats[64];
        union { long motion_sample; real refusal_message; } count_or_weight;
        count_or_weight.motion_sample = 0;
        unit_collect_seats(vehicle_get_outermost(parent), seats, (short *)&count_or_weight.motion_sample, 64);
        if ((short)count_or_weight.motion_sample > 0)
        {
            s_object_seat *seat = seats;
            long remaining = (word)count_or_weight.motion_sample;
            do
            {
                long candidate_index = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
                if (candidate_index != target_index && candidate_index != source_index && candidate_index != NONE)
                {
                    byte *candidate_object = *(byte **)(g_object_headers->data + (candidate_index & 0xffff) * 12 + 8);
                    if (!game_is_team_hostile(*(short *)(candidate_object + 0x138), *(short *)(object + 0x138)) &&
                        *(long *)(candidate_object + 0x12c) != NONE)
                    {
                        long tag;
                        
                        short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
                            target_index, previous_index, &tag, &count_or_weight.refusal_message);
                        if ((short)candidate != NONE && count_or_weight.refusal_message > 0.0f)
                        {
                            real distance = vocalization_get_player_weight(candidate_index);
                            real score = distance * count_or_weight.refusal_message;
                            if (score > best)
                            {
                                best = score;
                                chosen_weight = count_or_weight.refusal_message;
                                chosen_distance = distance;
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
    *distance_weight = chosen_distance;
    return chosen;
}

// Chooses the best speaker among the other actors in the joint behavior that the target's actor takes part
// in. require_related limits them to actors of the type that leads the target's type.
// @retail 0x20ec80
long vocalization_choose_joint_speaker(long target_index, s_audio_priority_table *table, byte const *request,
    long source_index, long previous_index, bool require_related, long *tag_index,
    short *type, real *weight, real *distance_weight)
{
    long chosen = NONE;
    real best = 0.0f;
    real chosen_weight = 0.0f;
    real chosen_distance = 0.0f;
    short chosen_type = NONE;
    long chosen_tag = NONE;
    if (target_index != NONE)
    {
        byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
        long actor_index = *(long *)(object + 0x12c);
        if (actor_index != NONE)
        {
            s_slot_owner_entry *owner = (s_slot_owner_entry *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_slot_owner_entry));
            /* the deepest running behavior that is a joint one */
            short slot = NONE;
            for (short i = owner->current; i >= 0; i--)
            {
                s_slot *candidate_slot = &owner->slots[i];
                if (candidate_slot->type != NONE)
                {
                    s_slot_handler *handler = g_actor_behavior_handler_table[candidate_slot->type];
                    if ((handler->kind == 2 || handler->kind == 1) && *(byte *)&handler->is_joint_behavior)
                    {
                        slot = i;
                        break;
                    }
                }
            }
            if (slot != NONE)
            {
                long action_index = *(long *)((byte *)&owner->slots[slot] + 0x10);
                byte *element = (byte *)element_502424_get(action_index);
                for (long i = 0; i < 10; i++)
                {
                    byte *entry = element + 4 + i * 0xc;
                    long index = *(long *)entry;
                    if (index != NONE && *(short *)(entry + 4) == 3 && index != *(long *)(object + 0x12c) &&
                        (!require_related || actor_can_follow_type(*(long *)(object + 0x12c), index)))
                    {
                        byte *candidate_actor = g_actors->data + (index & 0xffff) * 0x888;
                        long candidate_index = *(long *)(candidate_actor + 0x18);
                        if (candidate_index != NONE)
                        {
                            long tag;
                            real candidate_weight;
                            short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
                                target_index, previous_index, &tag, &candidate_weight);
                            if (candidate != NONE && candidate_weight > 0.0f)
                            {
                                real distance = vocalization_get_player_weight(*(long *)(candidate_actor + 0x18));
                                real score = distance * candidate_weight;
                                if (score > best)
                                {
                                    best = score;
                                    chosen_weight = candidate_weight;
                                    chosen_distance = distance;
                                    chosen_type = candidate;
                                    chosen_tag = tag;
                                    chosen = *(long *)(candidate_actor + 0x18);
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
    *distance_weight = chosen_distance;
    return chosen;
}

struct s_actor_point_request
{
    byte field_0[0x14];
    s_record_pool *pool;
    long iterator_index;
    long datum_index;
    long group_index;
    long actor_index;
    long next_actor_index;
    short type;
    short mode;
    real radius;
    real radius_squared;
    long index;
    point3f point;
    long result_index;
    real squared_distance;
};

struct s_actor_moving;
void actor_radius_iterator_initialize(s_actor_point_request *request, short mode, point3f const *point, short type, real radius);
s_actor_moving *actor_find_next_nearby(s_actor_point_request *request);
point3f *object_get_world_position(long object_index, point3f *result);

// Chooses the best speaker among the actors within 8 units of the target, on its side or against it. A
// close one scores up to half as much again. require_related limits them to actors of the type that leads
// the target's type, same_type to actors of the target's own type. Without a target the group ai_index is
// searched instead, or the enemies of that group.
// @retail 0x20e720
long vocalization_choose_nearby_speaker(bool same_team, long ai_index, s_audio_priority_table *table, byte const *request,
    long target_index, long source_index, long previous_index, bool require_related, bool same_type,
    long *tag_index, short *type, real *weight, real *distance_weight)
{
    long result = NONE;
    if (target_index == NONE)
    {
        if (ai_index != NONE)
        {
            if (same_team)
                return vocalization_choose_group_speaker(ai_index, table, request, previous_index, tag_index, type, weight, distance_weight);
            else
                return vocalization_choose_enemy_speaker(ai_index, table, request, previous_index, tag_index, type, weight, distance_weight);
        }
    }
    else
    {
        long chosen = NONE;
        real best = 0.0f;
        real chosen_weight = 0.0f;
        real chosen_distance = 0.0f;
        short chosen_type = NONE;
        long chosen_tag = NONE;
        byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
        byte *actor = NULL;
        long actor_index = *(long *)(object + 0x12c);
        if (actor_index != NONE)
            actor = g_actors->data + (actor_index & 0xffff) * 0x888;
        point3f position;
        object_get_world_position(target_index, &position);
        s_actor_point_request iterator;
        actor_radius_iterator_initialize(&iterator, *(short *)(object + 0x138), &position, !same_team, 8.0f);
        byte *candidate_actor;
        while ((candidate_actor = (byte *)actor_find_next_nearby(&iterator)) != NULL)
        {
            long candidate_index = *(long *)(candidate_actor + 0x18);
            if (candidate_index == target_index || candidate_index == source_index || candidate_index == NONE)
                continue;
            if (actor)
            {
                bool related = true;
                if (require_related)
                    related = actor_can_follow_type(*(long *)(object + 0x12c), iterator.result_index);
                else if (same_type)
                    related = *(short *)(actor + 4) == *(short *)(candidate_actor + 4);
                if (!related)
                    continue;
            }
            long tag;
            real candidate_weight;
            short candidate = vocalization_evaluate_speaker(source_index, table, request, candidate_index,
                target_index, previous_index, &tag, &candidate_weight);
            if (candidate != NONE && candidate_weight > 0.0f)
            {
                real distance = vocalization_get_player_weight(*(long *)(candidate_actor + 0x18));
                real x = position.x - *(real *)(candidate_actor + 0x238);
                real y = position.y - *(real *)(candidate_actor + 0x23c);
                real z = position.z - *(real *)(candidate_actor + 0x240);
                real score = distance * candidate_weight;
                real squared = (z * z + x * x) + y * y;
                if (squared < 0.0f)
                    squared = 0.0f;
                else if (squared > 64.0f)
                    squared = 64.0f;
                score *= (1.0f - squared * 0.015625f) * 0.5f + 1.0f;
                if (score > best)
                {
                    best = score;
                    chosen_weight = candidate_weight;
                    chosen_distance = distance;
                    chosen = *(long *)(candidate_actor + 0x18);
                    chosen_type = candidate;
                    chosen_tag = tag;
                }
            }
        }
        *tag_index = chosen_tag;
        *type = chosen_type;
        *weight = chosen_weight;
        *distance_weight = chosen_distance;
        result = chosen;
    }
    return result;
}

bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight);

/* a line that may be spoken: its type, the speaker, whom it is about, the sound and the weight in the random
   choice */
struct s_audio_selection
{
    short type;
    short unknown02;
    long object_index;
    long target_index;
    long tag_index;
    real weight;
};

static inline real vocalization_distance_squared(point3f const *a, point3f const *b)
{
	vector3f v;
	vector3d_from_points3d(a, b, &v);
	return length_sq3f(&v);
}

// Tests one rule of an event and, if it fits, chooses a speaker and adds the line to the results. Conditions
// that a rule leaves open lower the weight, so that more specific rules are preferred.
// category is the relation that vocalization_collect_event_candidates found, other_category the detail of the
// event, and first_state and second_state the actor types of target and source.
//
// Offsets in the rule (0x40 bytes): +8 who speaks, +0xc whom the line is about (0 target, 1 source), +0x14
// relation, +0x16 detail, +0x20 and +0x22 actor types of target and source plus one, +0x24 and +0x26
// conditions on source and target, +0x28 and +0x30 their object types, +0x2c the distance. Zero leaves a
// condition open.
// @retail 0x20c440
void vocalization_evaluate_rule(s_audio_priority_table *table, byte const *request, long target_index,
    long source, long previous_index, long ai_index, short category, short first_state,
    short second_state, short other_category, s_audio_selection *results, short *count)
{
    long chosen = NONE;
    short chosen_type = NONE;
    long tag = NONE;
    real base_weight = 0.0f;
    real scale = 1.0f;
    real weight = 0.0f;
    real distance = 0.0f;
    long source_unit = NONE;
    if (source != NONE && ((1 << g_object_headers->data[(source & 0xffff) * 12 + 3]) & 3))
        source_unit = source;
    bool eligible;
    byte *definition;
    short entry = *(short const *)(request + 2);
    if (entry < 0 || entry >= table->count)
        eligible = false;
    else
    {
        definition = (byte *)&table->entries[entry];
        base_weight = *(real *)(definition + 0x34);
        eligible = true;
        short required = *(short const *)(request + 0x14);
        if (!required)
        {
            if (category != 0 && category != NONE)
                scale = 0.8f;
        }
        else if (required != category)
            eligible = false;
        if (eligible)
        {
            required = *(short const *)(request + 0x16);
            if (!required)
            {
                if (other_category != NONE && other_category != 0)
                    scale *= 0.8f;
            }
            else if (other_category != required)
                eligible = false;
        }
        if (eligible)
        {
            required = *(short const *)(request + 0x20) - 1;
            short other_required = *(short const *)(request + 0x22) - 1;
            if (first_state != NONE && required == NONE)
                scale *= 0.6f;
            else if (first_state != required)
                eligible = false;
            if (eligible)
            {
                if (second_state != NONE && other_required == NONE)
                    scale *= 0.6f;
                else if (second_state != other_required)
                    eligible = false;
            }
        }
        if (eligible)
            eligible = vocalization_is_object_match(*(short const *)(request + 0x24), source, &scale);
    }
    if (eligible)
        eligible = vocalization_is_object_match(*(short const *)(request + 0x26), target_index, &scale);
    if (eligible && *(long const *)(request + 0x28))
        eligible = vocalization_has_object_type(source, *(long const *)(request + 0x28), &scale);
    if (eligible && *(long const *)(request + 0x30))
        eligible = vocalization_has_object_type(target_index, *(long const *)(request + 0x30), &scale);
    if (eligible && *(short const *)(request + 0x2c))
    {
        eligible = false;
        if (target_index != NONE && source != NONE)
        {
            point3f target_position;
            point3f source_position;
            object_get_world_position(target_index, &target_position);
            object_get_world_position(source, &source_position);
            real squared = vocalization_distance_squared(&target_position, &source_position);
            // 1 to 5: within 1, 2.5, 5 and 10 units, and farther away. 6 and 7: within 3 units, before and
            // behind the target. 8 and 9: the source is more than 1 unit above or below the target.
            switch (*(short const *)(request + 0x2c))
            {
            case 1: eligible = squared <= 1.0f; break;
            case 2: eligible = squared <= 6.25f && squared > 1.0f; break;
            case 3: eligible = squared <= 25.0f && squared > 6.25f; break;
            case 4: eligible = squared <= 100.0f && squared > 25.0f; break;
            case 5: eligible = squared > 100.0f; break;
            case 6:
                if (squared < 9.0f)
                {
                    byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
                    vector3f direction;
                    vector3d_from_points3d(&target_position, &source_position, &direction);
                    eligible = dot3f((vector3f *)(object + 0x70), &direction) > 0.0f;
                }
                break;
            case 7:
                if (squared < 9.0f)
                {
                    byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
                    vector3f direction;
                    vector3d_from_points3d(&target_position, &source_position, &direction);
                    eligible = dot3f((vector3f *)(object + 0x70), &direction) < 0.0f;
                }
                break;
            case 8: eligible = source_position.z - target_position.z > 1.0f; break;
            case 9: eligible = source_position.z - target_position.z < -1.0f; break;
            }
            if (eligible)
                scale *= 1.5f;
        }
    }
    base_weight = scale * base_weight;
    if (eligible && base_weight > 0.0f && definition)
    {
        long response_target;
        switch (*(short const *)(request + 0xc))
        {
        case 0: response_target = target_index; break;
        case 1: response_target = source; break;
        default: response_target = NONE; break;
        }
        // 0 the target, 1 the source, 2 a nearby ally, 4 a nearby enemy, 5 someone in the target's vehicle,
        // 6 a partner in a joint behavior, 7 the group, 8 a nearby leader, 9 a leader in the joint
        // behavior, 10 the target's clump, 11 a nearby ally of the target's type.
        switch (*(short const *)(request + 8))
        {
        case 0:
            if (target_index != NONE)
            {
                chosen = target_index;
                chosen_type = vocalization_evaluate_speaker(source, table, request, target_index, target_index, previous_index, &tag, &weight);
                if (weight > 0.0f)
                    distance = vocalization_get_player_weight(target_index);
            }
            break;
        case 1:
            if (source_unit != NONE)
            {
                chosen = source_unit;
                chosen_type = vocalization_evaluate_speaker(source, table, request, source_unit, target_index, previous_index, &tag, &weight);
                if (weight > 0.0f)
                    distance = vocalization_get_player_weight(source_unit);
            }
            break;
        case 2:
            chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index, source, previous_index,
                false, false, &tag, &chosen_type, &weight, &distance);
            break;
        case 11:
            chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index, source, previous_index,
                false, true, &tag, &chosen_type, &weight, &distance);
            break;
        case 3:
            break;
        case 4:
            chosen = vocalization_choose_nearby_speaker(false, ai_index, table, request, target_index, source, previous_index,
                false, false, &tag, &chosen_type, &weight, &distance);
            break;
        case 5:
            if (target_index != NONE)
                chosen = vocalization_choose_vehicle_speaker(table, request, target_index, source, previous_index, &tag, &chosen_type, &weight, &distance);
            break;
        case 6:
            if (target_index != NONE)
                chosen = vocalization_choose_joint_speaker(target_index, table, request, source, previous_index, false, &tag, &chosen_type, &weight, &distance);
            break;
        case 7:
            if (ai_index != NONE)
                chosen = vocalization_choose_group_speaker(ai_index, table, request, previous_index, &tag, &chosen_type, &weight, &distance);
            break;
        case 8:
            chosen = vocalization_choose_nearby_speaker(true, ai_index, table, request, target_index, source, previous_index,
                true, false, &tag, &chosen_type, &weight, &distance);
            break;
        case 9:
            chosen = vocalization_choose_joint_speaker(target_index, table, request, source, previous_index, true, &tag, &chosen_type, &weight, &distance);
            break;
        case 10:
            chosen = vocalization_choose_clump_speaker(table, request, target_index, source, previous_index, &tag, &chosen_type, &weight, &distance);
            break;
        }
        real final_weight = distance * weight * base_weight;
        if (chosen != NONE && final_weight > 0.0f)
        {
            results[*count].object_index = chosen;
            results[*count].target_index = response_target;
            results[*count].type = chosen_type;
            results[*count].tag_index = tag;
            results[*count].weight = final_weight;
            ++*count;
        }
    }
}

bool game_allegiance_has_hostile_allies(short team_a, short team_b);

// Collects the lines of all rules of an event type (group_index) that fit the target and the source. The
// rules are told how the two teams stand: 0 neither has one, 3 not hostile, 4 hostile, 5 allies who have
// fallen out.
// @retail 0x20cbd0
void vocalization_collect_event_candidates(short group_index, s_audio_priority_table *table, long target_index,
    long source_index, long previous_index, long ai_index, short category,
    s_audio_selection *results, short maximum_count, short *count)
{
    long target_team = NONE;
    long source_team = NONE;
    long relation = 2;
    short source_type = NONE;
    short target_type = NONE;
    byte *data = (byte *)table;
    if (group_index >= 0 && group_index < *(long *)(data + 0x1c))
    {
        short *group = *(short **)(data + 0x20) + group_index * 2;
        if (target_index != NONE)
        {
            byte *object = *(byte **)(g_object_headers->data + (target_index & 0xffff) * 12 + 8);
            target_team = *(short *)(object + 0x138);
            long actor_index = *(long *)(object + 0x12c);
            if (actor_index != NONE)
                target_type = *(short *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 4);
        }
        if (source_index != NONE)
        {
            byte *object = *(byte **)(g_object_headers->data + (source_index & 0xffff) * 12 + 8);
            if ((1 << object[0xaa]) & 3)
            {
                source_team = *(short *)(object + 0x138);
                long actor_index = *(long *)(object + 0x12c);
                if (actor_index != NONE)
                    source_type = *(short *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 4);
            }
        }
        if (source_team == NONE && target_team == NONE)
            relation = 0;
        else if (source_team != NONE && source_team == target_team)
            relation = 3;
        else if (game_allegiance_has_hostile_allies((short)target_team, (short)source_team))
            relation = 5;
        else if (!game_is_team_hostile((short)target_team, (short)source_team))
            relation = 3;
        else if (game_is_team_hostile((short)target_team, (short)source_team))
            relation = 4;
        short *count_ptr = &group[1];
        if (*count_ptr > 0)
        {
            for (short index = group[0]; index < group[0] + *count_ptr; ++index)
            {
                if (*count >= maximum_count)
                    break;
                vocalization_evaluate_rule(table, *(byte **)(data + 0xc) + index * 0x40, target_index, source_index, previous_index,
                    ai_index, (short)relation, target_type, source_type, category, results, count);
            }
        }
    }
    else
        *count = 0;
}

void __stdcall vocalization_notify_listeners(short type, long record_index, long speaker_index, void *source);
void vocalization_mark_chain_for_release(long node_index);

// Removes a line from the queue because its unit stops saying it. If the listeners have not been told yet,
// its message is sent to them now and the lines that reply to it are removed as well.
// @retail 0x20fec0
void vocalization_on_dialogue_stop(long speaker_index, long record_index)
{
    if (record_index != NONE)
    {
        byte *speaker = *(byte **)(g_object_headers->data + (speaker_index & 0xffff) * 12 + 8);
        long team = *(short *)(speaker + 0x138);
        short side = (short)ai_team_get_side((short)team);
        long absolute_index = record_index & 0xffff;
        s_record_pool *pool = g_vocalization_records;
        __assume(pool != NULL);
        s_node_owner *queue = (s_node_owner *)((byte *)g_vocalization_queues + side * 0x7dc);
        byte *record = pool->data;
        __assume(record != NULL);
        record += absolute_index * 0x54;
        if (!record[0x41])
        {
            if (*(long *)(record + 0x2c))
                vocalization_notify_listeners(NONE, NONE, *(long *)(record + 4), record + 0x24);
            vocalization_mark_chain_for_release(record_index);
            vocalization_queue_release_marked(queue);
        }
        else
        {
            record[0x48] = true;
            vocalization_queue_release_marked(queue);
        }
    }
}

void unit_dialogue_start(long unit_index, void const *request);

/* what unit_dialogue_start takes: the line, its sound, its record in the queue and its context */
struct s_unit_dialogue_queued_request
{
    short priority;
    short entry_index;
    long sound_tag_index;
    short notification_delay_ticks;
    short post_playback_delay_ticks;
    short permutation;
    byte field_e[2];
    long record_index;
    byte event_details[0x1c];
};

// Starts the lines whose time has come in the queues of both sides and removes those that may not start any
// more, with their replies. A line that the unit cannot say yet, because it is saying one that is as
// important, stays in the queue. Priorities 13 and 14 also interrupt a line of the same priority.
// @retail 0x20fb30
void vocalization_queues_update(void)
{
    s_audio_priority_table *table = audio_priority_table();
    long current_time = g_game_time_globals->game_time;
    for (short side = 0; side < 2; side++)
    {
        s_node_owner *queue = (s_node_owner *)((byte *)g_vocalization_queues + side * 0x7dc);
        for (long node_index = queue->first; node_index != NONE; )
        {
            byte *record = g_vocalization_records->data + (node_index & 0xffff) * 0x54;
            if (!record[0x48])
            {
                if (*(long *)(record + 0x14) >= current_time)
                    break;
                if (!record[0x40])
                {
                    s_audio_priority_definition *definition = &table->entries[*(short *)(record + 2)];
                    bool has_pending_event = false;
                    if (vocalization_can_play_queued_line(node_index, table, &has_pending_event))
                    {
                        byte *speaker = *(byte **)(g_object_headers->data + (*(long *)(record + 4) & 0xffff) * 12 + 8);
                        byte *dialogue_state = speaker + *(short *)(speaker + 0x342);
                        short line_priority = *(short *)(record + 0x22);
                        if (TEST_FIELD_BIT(((s_vocalization_unit_flags *)speaker)->blocked) && line_priority != 15)
                            goto next_record;
                        short current_priority = *(short *)(dialogue_state + 0xc);
                        if (current_priority)
                        {
                            bool can_interrupt;
                            switch ((long)line_priority)
                            {
                            case 12:
                                if (current_priority >= 10 && !dialogue_state[0x49])
                                    goto next_record;
                                can_interrupt = line_priority > current_priority;
                                break;
                            case 13:
                            case 14:
                                can_interrupt = line_priority >= current_priority;
                                break;
                            default:
                                can_interrupt = line_priority > current_priority;
                                break;
                            }
                            if (!can_interrupt)
                                goto next_record;
                        }
                        s_unit_dialogue_queued_request request;
                        request.priority = *(short *)((byte *)definition + 0xa);
                        request.entry_index = *(short *)(record + 2);
                        request.sound_tag_index = *(long *)(record + 8);
                        request.notification_delay_ticks = *(short *)(record + 0x18);
                        request.post_playback_delay_ticks = *(short *)(record + 0x1a);
                        request.record_index = node_index;
                        memcpy(request.event_details, record + 0x24, sizeof(request.event_details));
                        request.permutation = *(short *)(record + 0x20);
                        unit_dialogue_start(*(long *)(record + 4), &request);
                        record[0x40] = true;
                    }
                    else
                    {
                        if (has_pending_event)
                            vocalization_notify_listeners(NONE, NONE, *(long *)(record + 4), record + 0x24);
                        vocalization_mark_chain_for_release(node_index);
                    }
                }
            }
next_record:
            node_index = *(long *)(record + 0x50);
        }
        vocalization_queue_release_marked(queue);
    }
}
