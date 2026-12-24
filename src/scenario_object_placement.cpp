// @flags /O2 /Ob1 /arch:SSE /Gr
/* SCENARIO_OBJECT_PLACEMENT.CPP: the scenario's object placements

The objects the scenario places, made from its datums
and palettes when a map or structure bsp loads, and kept in step with the
game. object_placement_allocate_globals and object_placement_on_map_load
(object_placement_allocate_globals, object_placement_on_map_load) are in scenario_placement_setup.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_iterator.h"
#include "loop_allocator.h"
#include <string.h>

typedef long string_handle;

/* the object type definitions' scenario fields (g_object_type_definition_table, by object type) */
struct s_object_type_placement_view
{
	byte unknown00[0xa];
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
};

enum
{
	k_object_type_count = 13
};

/* a block of the scenario (g_scenario), at the offsets above */
struct s_scenario_block
{
	long count;
	byte *elements;
};

/* the scenario's cluster references block at +0x380 */
struct s_scenario_cluster_view
{
	byte unknown000[0x380];
	s_scenario_block cluster_references;
};

/* an object the scenario places (a datum of a per-type block) */
struct s_scenario_object_placement
{
	short palette_index;
	short name_index;
	dword flags;
	point3f position;
	vector3f rotation;
	real scale;
	byte unknown24[2];
	word bsp_mask;
	long unique_id;
	short origin_bsp_index;
	char type;
	char source;
	char bsp_policy;
	byte unknown31[3];
	long model_choice_id;
	long tint_mask;
	dword tint_colors[4];
	byte unknown4c[0x5a - 0x4c];
	word multiplayer_flags;
};

/* a palette entry (0x28 bytes) */
struct s_scenario_palette_entry
{
	byte unknown00[4];
	long tag_index;
	byte unknown08[0x28 - 0x8];
};

/* what a new object is made from (b7930) */
struct s_object_placement_data
{
	byte unknown00[4];
	long unique_id;
	long origin_bsp_type_source;
	long model_choice_id;
	long scenario_index;
	char bsp_policy;
	byte unknown15[3];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown40[0x58 - 0x40];
	real scale;
	byte unknown5c[0x74 - 0x5c];
	long tint_mask;
	color3f tint_colors[4];
};

/* the object fields the placement code reads */
struct s_placement_object
{
	long tag_index;
	union
	{
		struct
		{
			dword unknown0 : 7;
			dword hidden : 1;
			dword is_in_clusters : 1;
			dword unknown9 : 18;
			dword hidden_by_bsp : 1;
			dword : 4;
		} flags;
		dword flag_bits;
	};
	byte unknown08[0xc];
	long parent_object_index;
	byte unknown18[2];
	short placement_index;
	byte unknown1c[0x30 - 0x1c];
	point3f bounds_center;
	byte unknown3c[0xaa - 0x3c];
	char type;
	char placement_source;
	short name_index;
	char bsp_index;
	byte unknownaf;
	char bsp_policy;
	byte unknownb1[0xd4 - 0xb1];
	long simulation_index;
};

struct s_placement_object_header
{
	byte unknown00[8];
	s_placement_object *object;
};

#define PLACEMENT_OBJECT(index) (((s_placement_object_header *)g_object_headers->data)[(index) & 0xffff].object)

struct s_object_placement_globals
{
	short last_bsp_index;
	short unknown2;
};

extern s_object_placement_globals *g_object_placement_globals;
/* the maximum number of each type's scenario objects */
long g_object_placement_limit_table[k_object_type_count] = { 0x80, 0x100, 0x80, 0x100, 0, 0, 0x7d0, 0x190, 0x64, 0x1f4, 0x100, 0x400, 0x80 };

#define OBJECT_TYPE_PLACEMENT(type) ((s_object_type_placement_view *)g_object_type_definition_table[type])
extern short g_scenario_loaded_structure;
struct s_object_list;
extern s_object_list *g_object_globals;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
struct s_data_header_40;
extern s_data_header_40 *g_object_memory;

#define SCENARIO_BLOCK(offset) ((s_scenario_block *)((byte *)g_scenario + (offset)))

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif
#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif
#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif

void __stdcall loading_progress_begin(char const *status);
void loading_progress_end();
void __stdcall object_add_to_clusters(long object_index, long unknown);
bool __stdcall object_is_tied_to_player(long object_index);
struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
void angles_get_forward_and_up(vector3f const *rotation, vector3f *forward, vector3f *up);
color3f *unpack_color3f(dword pixel, color3f *color);
void object_make_inactive(long object_index);
void __stdcall object_remove_from_clusters(long object_index);
void __stdcall object_prepare_for_freeing(long object_index, bool a);
void __stdcall object_free_with_children(long object_index, bool a);
bool trigger_volume_contains_point(long cluster_index, point3f const *point);
long object_create_from_scenario(s_scenario_object_placement const *datum, long type, long index, s_scenario_block *palette, bool a, bool b);
void objects_collect_garbage();
long object_find_by_identifier(long const *unique_id);
void loop_compact(s_loop_allocator *loop);

/* a type's scenario datums (and their size) and palette */
PRIVATE inline s_scenario_block *scenario_get_placement_block(void *scenario, long type, long *datum_size)
{
	s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);

	*datum_size = definition->scenario_datum_size;
	return (s_scenario_block *)((byte *)scenario + definition->scenario_datums_offset);
}

PRIVATE inline s_scenario_block *scenario_type_palette_block(void *scenario, long type)
{
	return (s_scenario_block *)((byte *)scenario + OBJECT_TYPE_PLACEMENT(type)->scenario_palette_offset);
}

/* a scenario object of a type, NULL out of range */
// @retail 0xd5260
s_scenario_object_placement *scenario_lookup_spawn_record(long type, long index)
{
	s_scenario_object_placement *result = NULL;

	if (OBJECT_TYPE_PLACEMENT(type)->scenario_datums_offset != NONE && OBJECT_TYPE_PLACEMENT(type)->scenario_palette_offset != NONE)
	{
		long size = OBJECT_TYPE_PLACEMENT(type)->scenario_datum_size;
		s_scenario_block *block = (s_scenario_block *)((byte *)g_scenario + OBJECT_TYPE_PLACEMENT(type)->scenario_datums_offset);

		if (PIN(index, 0, block->count - 1) == index)
			result = (s_scenario_object_placement *)(block->elements + size * index);
	}
	return result;
}

/* whether an object of this type made from this tag can be placed by more
   than its name (it can be damaged, or is scenery with a damage model) */
/* the standard marker (docs/DECOMPILING.md): (1) with it this body matches
   byte for byte, in the build's standard /Gr convention (type in ecx,
   tag_index in edx, plain ret); without it LTCG passes tag_index in eax and
   keeps the mask in edx (score 19), and the caller object_placement_is_map_spawn differs only in
   loading tag_index into eax (score 2). (2) retail holds no reference to
   object_placement_can_persist's address; its three callers (object_placement_hide_or_delete at 0xd52e0,
   object_placement_spawn_missing_bsp_objects at 0xd57cd, object_placement_is_map_spawn at 0xd5a2e) are LTCG
   code that pass type in ecx and tag_index in edx. (3) tried: an explicit __fastcall (score 19, LTCG still
   moves tag_index to eax), a volatile read of tag_index (score 30) and
   copying tag_index to a local first (score 19). */
// @retail 0xd5990 standard
bool object_placement_can_persist(long type, long tag_index)
{
	dword type_mask = 1 << type;
	bool result = (type_mask & 0x199f) != 0;

	if (!result && (type_mask & 0x40))
	{
		byte *definition = g_tag_instances[tag_index & 0xffff].bytes;

		if (definition)
		{
			long model_index = *(long *)(definition + 0x38);

			if (model_index != NONE)
				result = *(long *)(g_tag_instances[model_index & 0xffff].bytes + 0x60) > 0;
		}
	}
	return result;
}

/* a scenario object's palette entry */
// @retail 0xd58a0
s_scenario_palette_entry *scenario_get_placement_palette_entry(s_scenario_object_placement const *datum, void *scenario)
{
	s_scenario_palette_entry *result = NULL;

	if (datum->palette_index != NONE)
	{
		long palette_index = datum->palette_index;
		long type = datum->type;

		if (PIN(type, 0, 12) == type)
		{
			short offset = OBJECT_TYPE_PLACEMENT(type)->scenario_palette_offset;

			if (offset != NONE)
			{
				s_scenario_block *palette = (s_scenario_block *)((byte *)scenario + offset);

				if (PIN(palette_index, 0, palette->count - 1) == palette_index)
					result = &((s_scenario_palette_entry *)palette->elements)[palette_index];
			}
		}
	}
	return result;
}

/* how a scenario object picks its structure bsps: 0 any, 1 its own,
   2 those in its mask */
// @retail 0xd5a70
long object_placement_get_bsp_policy(s_scenario_object_placement const *datum)
{
	long result = NONE;

	switch (datum->bsp_policy)
	{
	case 0:
		switch (datum->source)
		{
		case 0:
			result = 1;
			break;
		case 1:
			if (datum->origin_bsp_index == NONE || ((1 << datum->type) & 0x181f))
				result = 0;
			else
				result = 1;
			break;
		}
		break;
	case 1:
		result = 0;
		break;
	case 2:
		result = 2;
		break;
	}
	return result;
}

/* whether a scenario object is made with its map */
// @retail 0xd59f0
bool object_placement_is_map_spawn(s_scenario_object_placement const *datum)
{
	bool creatable = !(datum->flags & 1);
	short name_index = datum->name_index;
	bool persistent = false;

	if (name_index != NONE)
	{
		persistent = true;
	}
	else
	{
		s_scenario_palette_entry *entry = scenario_get_placement_palette_entry(datum, g_scenario);

		if (entry && entry->tag_index != NONE)
			persistent = object_placement_can_persist(datum->type, entry->tag_index);
	}

	bool global = datum->name_index != NONE || object_placement_get_bsp_policy(datum) != 1;

	return creatable && (persistent || global);
}

/* whether a scenario object belongs on the current structure bsp */
// @retail 0xd5910
bool object_placement_can_spawn_here(s_scenario_object_placement const *datum, bool force)
{
	bool creatable = !(datum->flags & 1);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (datum->bsp_policy != 2)
		{
			bool unplaced = datum->origin_bsp_index == NONE || datum->origin_bsp_index == g_scenario_loaded_structure;
			bool named = datum->name_index != NONE || object_placement_is_map_spawn(datum);

			if (unplaced || named)
				return true;
			return false;
		}
		result = (datum->bsp_mask & (1 << g_scenario_loaded_structure)) != 0;
	}
	return result;
}

/* the scenario's cluster references, sorted by their key (scenario
   +0x380), and their binary searches */
struct s_scenario_cluster_reference
{
	long key;
	short cluster_index;
	short unknown06;
};

typedef bool (__stdcall *t_cluster_reference_lower_compare)(s_scenario_cluster_reference const *, long);
typedef bool (__stdcall *t_cluster_reference_upper_compare)(long, s_scenario_cluster_reference const *);

// @retail 0xd5350
bool __stdcall cluster_reference_less_than_key(s_scenario_cluster_reference const *reference, long key)
{
	return reference->key < key;
}

// @retail 0xd5370
bool __stdcall cluster_reference_key_less_than(long key, s_scenario_cluster_reference const *reference)
{
	return reference->key < key;
}

// @retail 0xd5ac0
s_scenario_cluster_reference *cluster_reference_lower_bound(s_scenario_cluster_reference *first,
	s_scenario_cluster_reference *last, long const *key,
	t_cluster_reference_lower_compare compare)
{
	long count = last - first;

	while (count > 0)
	{
		long half = count / 2;
		s_scenario_cluster_reference *middle = first + half;

		if (compare(middle, *key))
		{
			first = middle + 1;
			count -= half + 1;
		}
		else
		{
			count = half;
		}
	}
	return first;
}

// @retail 0xd5b10
s_scenario_cluster_reference *cluster_reference_upper_bound(s_scenario_cluster_reference *first,
	s_scenario_cluster_reference *last, long const *key,
	t_cluster_reference_upper_compare compare)
{
	long count = last - first;

	while (count > 0)
	{
		long half = count / 2;
		s_scenario_cluster_reference *middle = first + half;

		if (!compare(*key, middle))
		{
			first = middle + 1;
			count -= half + 1;
		}
		else
		{
			count = half;
		}
	}
	return first;
}

/* whether an object is in one of the clusters a pair of structure bsps
   share (true when the scenario lists none) */
// @retail 0xd5390
bool object_can_use_bsp_transition(long object_index, long key)
{
	s_scenario_cluster_view *scenario = (s_scenario_cluster_view *)g_scenario;
	bool listed = false;
	bool result = false;

	if (scenario->cluster_references.count > 0)
	{
		s_scenario_cluster_reference *first = (s_scenario_cluster_reference *)scenario->cluster_references.elements;
		s_scenario_cluster_reference *last = first + scenario->cluster_references.count;
		s_scenario_cluster_reference *lower =
			cluster_reference_lower_bound(first, last, &key, cluster_reference_less_than_key);
		s_scenario_cluster_reference *upper =
			cluster_reference_upper_bound(first, last, &key, cluster_reference_key_less_than);
		s_record_pool *objects = g_object_headers;

		for (s_scenario_cluster_reference *reference = lower; !result && reference < upper; reference++)
		{
			if (reference->cluster_index != NONE)
			{
				result = false;
				listed = true;
				long cluster_index = reference->cluster_index;

				if (object_index != NONE &&
					trigger_volume_contains_point(cluster_index,
						&((s_placement_object_header *)objects->data)[object_index & 0xffff].object->bounds_center))
				{
					result = true;
				}
			}
		}
	}
	if (!listed)
		return true;
	return result;
}

/* whether an object placed on one structure bsp stays on another */
// @retail 0xd5460
bool object_placement_can_cross_bsp(short previous_bsp_index, short bsp_index, long object_index)
{
	bool result = false;

	if (bsp_index != NONE)
	{
		char object_bsp_index = PLACEMENT_OBJECT(object_index)->bsp_index;

		if (previous_bsp_index != object_bsp_index)
			previous_bsp_index = PLACEMENT_OBJECT(object_index)->bsp_index;

		long b = bsp_index;
		long a = previous_bsp_index;
		long low = MIN(a, b);
		long high = MAX(a, b);

		result = object_bsp_index == bsp_index || object_bsp_index == NONE ||
			object_can_use_bsp_transition(object_index, (high << 16) | (low & 0xffff));
	}
	return result;
}

/* whether an object stays after a structure bsp switch, by its policy */
// @retail 0xd54e0
bool object_placement_can_stay(long object_index, s_scenario_object_placement const *datum, short bsp_index, short previous_bsp_index)
{
	bool result = false;

	switch (PLACEMENT_OBJECT(object_index)->bsp_policy)
	{
	case 0:
		result = object_placement_can_cross_bsp(previous_bsp_index, bsp_index, object_index);
		break;
	case 1:
		result = bsp_index == datum->origin_bsp_index;
		break;
	case 2:
		result = ((1 << bsp_index) & datum->bsp_mask) != 0;
		break;
	case NONE:
		result = false;
		break;
	}
	return result;
}

/* brings back an object the structure bsp switch had hidden */
__forceinline void object_placement_unhide(long object_index)
{
	s_placement_object *object = PLACEMENT_OBJECT(object_index);

	object->flags.hidden = false;
	if (!TEST_FIELD_BIT(object->flags.is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
		object_add_to_clusters(object_index, 0);
}

/* hides an object that isn't on the current structure bsp, or deletes it */
// @retail 0xd52b0
void object_placement_hide_or_delete(long object_index)
{
	s_record_pool *objects = g_object_headers;
	s_placement_object *object = PLACEMENT_OBJECT(object_index);
	bool persistent = object->name_index != NONE || object_placement_can_persist(object->type, object->tag_index);

	if (persistent)
	{
		s_placement_object *current = ((s_placement_object_header *)objects->data)[object_index & 0xffff].object;

		object_make_inactive(object_index);
		if (TEST_FIELD_BIT(current->flags.is_in_clusters))
			object_remove_from_clusters(object_index);
		dword *flags = &current->flag_bits;
		*flags |= 0x80;
		current->flag_bits |= 0x8000000;
	}
	else
	{
		bool attached = false;

		if (g_current_game_options->mode == 4)
			attached = object->simulation_index != NONE;
		if (!attached)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
	}
}

/* brings back an object hidden by a structure bsp switch */
// @retail 0xd4ff0
void object_placement_restore_hidden(long object_index)
{
	s_placement_object *object = PLACEMENT_OBJECT(object_index);

	if (TEST_FIELD_BIT(object->flags.hidden) && TEST_FIELD_BIT(object->flags.hidden_by_bsp))
	{
		object_placement_unhide(object_index);
		object->flags.hidden_by_bsp = false;
		object->bsp_index = (char)g_scenario_loaded_structure;
	}
}

/* an iterator over placed objects: the current pointer, then the object iterator */
struct s_placement_object_iterator
{
	s_placement_object *object;
	s_object_table_cursor iterator;
};

/* keeps the placed objects in step with a structure bsp switch */
// @retail 0xd4e60
void __stdcall object_placement_on_bsp_change(short bsp_index)
{
	short previous_bsp_index = g_object_placement_globals->last_bsp_index;

	if (previous_bsp_index != bsp_index)
	{
		s_placement_object_iterator iteration;

		object_iterator_new(&iteration.iterator, NONE, 0);
		for (iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator); iteration.object;
			iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator))
		{
			if (iteration.object->parent_object_index != NONE || iteration.object->placement_source == NONE)
				continue;

			s_scenario_object_placement *datum = ((1 << iteration.object->placement_source) & 3) ?
				scenario_lookup_spawn_record(iteration.object->type, iteration.object->placement_index) : NULL;
			bool hidden = TEST_FIELD_BIT(iteration.object->flags.hidden);
			bool hidden_by_switch = TEST_FIELD_BIT(iteration.object->flags.hidden_by_bsp);
			long object_index = iteration.iterator.object_index;
			bool stays = object_placement_can_stay(object_index, datum, bsp_index, previous_bsp_index);
			bool keep = object_is_tied_to_player(object_index) ? true : stays;

			if (hidden)
			{
				if (!keep)
					continue;
				if (hidden_by_switch)
				{
					object_placement_unhide(object_index);
					iteration.object->flags.hidden_by_bsp = false;
				}
			}
			else if (!keep)
			{
				object_placement_hide_or_delete(object_index);
				continue;
			}
			if (bsp_index != NONE)
				iteration.object->bsp_index = (char)bsp_index;
		}
	}
	g_object_placement_globals->last_bsp_index = bsp_index;
}

/* fills in the data a scenario object is made from */
// @retail 0xd5060
bool object_placement_build_from_scenario(s_scenario_block *palette, long type, long unknown10,
	s_scenario_object_placement const *datum, bool unknown, s_object_placement_data *data)
{
	bool create = !((datum->flags >> 6) & 1);
	bool result = false;
	s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);

	if (type == 6 && g_current_game_options->state == 2)
	{
		word multiplayer_flags = datum->multiplayer_flags;

		if (multiplayer_flags != 0 && multiplayer_flags != 0x7f)
		{
			switch (*(long *)((byte *)g_current_game_options + 0x180))
			{
			case 1:
				create = (byte)datum->multiplayer_flags & 1;
				break;
			case 2:
				create = ((byte)multiplayer_flags >> 1) & 1;
				break;
			case 3:
				create = ((byte)multiplayer_flags >> 2) & 1;
				break;
			case 4:
				create = ((byte)multiplayer_flags >> 3) & 1;
				break;
			case 7:
				create = ((byte)multiplayer_flags >> 4) & 1;
				break;
			case 8:
				create = ((byte)multiplayer_flags >> 5) & 1;
				break;
			case 9:
				create = ((byte)multiplayer_flags >> 6) & 1;
				break;
			}
		}
	}

	if (create && definition && datum->palette_index != NONE &&
		PIN(datum->palette_index, 0, palette->count - 1) == datum->palette_index)
	{
		s_scenario_palette_entry *entry = &((s_scenario_palette_entry *)palette->elements)[datum->palette_index];
		long tag_index = entry->tag_index;

		if (tag_index != NONE)
		{
			object_placement_set_defaults(data, entry->tag_index, NONE, NULL);
			data->position = datum->position;
			data->scale = datum->scale > 0.0f ? datum->scale : 1.0f;
			vector3f const *rotation = &datum->rotation;
			vector3f const *const &kept = rotation;

			angles_get_forward_and_up(kept, &data->forward, &data->up);
			data->bsp_policy = (char)object_placement_get_bsp_policy(datum);
			result = true;
			if (((1 << type) & 0x847) && (word)definition->scenario_datum_size >= 0x4c)
			{
				data->model_choice_id = datum->model_choice_id;
				data->tint_mask = datum->tint_mask;
				for (long i = 0; i < 4; i++)
					unpack_color3f(datum->tint_colors[i], &data->tint_colors[i]);
			}
		}
		data->unique_id = datum->unique_id;
		data->origin_bsp_type_source = *(long *)&datum->origin_bsp_index;
		if (unknown && ((1 << datum->type) & 0x1883))
			data->flags |= 8;
		else if (((byte)(datum->flags >> 8) & 1))
			data->flags |= 8;
		else
			data->flags &= ~8;
		data->scenario_index = unknown10;
	}
	return result;
}

/* makes the scenario's objects that come with the map */
// @retail 0xd5560
void object_placement_spawn_map_objects(bool skip_existing)
{
	void *scenario = g_scenario;

	for (long type = 0; type < k_object_type_count; type++)
	{
		s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);
		s_object_type_placement_view *palette_definition = OBJECT_TYPE_PLACEMENT(type);

		if (definition->scenario_datums_offset != NONE && definition->scenario_palette_offset != NONE)
		{
			long size;
			s_scenario_block *block = scenario_get_placement_block(scenario, type, &size);
			s_scenario_block *palette = (s_scenario_block *)((byte *)scenario + palette_definition->scenario_palette_offset);

			for (short i = 0; i < block->count; i++)
			{
				s_scenario_object_placement *datum = (s_scenario_object_placement *)(block->elements + i * size);
				bool create = object_placement_is_map_spawn(datum);

				if (skip_existing && object_find_by_identifier(&datum->unique_id) != NONE)
					continue;
				if (create)
				{
					object_create_from_scenario(datum, type, i, palette, true, true);
					objects_collect_garbage();
				}
			}
		}
	}
}

/* a bit for each scenario object of every type (5176 in all) */
struct s_scenario_object_bits
{
	dword bits[0xa2];

	void clear()
	{
		memset(bits, 0, sizeof(bits));
	}
};

PRIVATE __forceinline bool object_placement_is_bsp_eligible(s_scenario_object_placement const *datum, bool force)
{
	bool creatable = !(datum->flags & 1);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (datum->bsp_policy != 2)
		{
			bool unplaced = datum->origin_bsp_index == NONE || datum->origin_bsp_index == g_scenario_loaded_structure;
			bool named = datum->name_index != NONE || object_placement_is_map_spawn(datum);

			if (unplaced || named)
				return true;
			return false;
		}
		result = (datum->bsp_mask & (1 << g_scenario_loaded_structure)) != 0;
	}
	return result;
}

/* makes the scenario's objects that belong on a new structure bsp and
   don't exist yet */
// @retail 0xd5640
void object_placement_spawn_missing_bsp_objects()
{
	void *scenario = g_scenario;
	long first_bits[k_object_type_count];
	s_scenario_object_bits existing;
	long type;

	existing.clear();
	long bit_count = 0;
	for (type = 0; type < k_object_type_count; type++)
	{
		s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);

		if (definition->scenario_datums_offset != NONE && definition->scenario_palette_offset != NONE)
		{
			first_bits[type] = bit_count;
			bit_count += g_object_placement_limit_table[type];
		}
		else
		{
			first_bits[type] = NONE;
		}
	}

	struct { s_placement_object *object; s_object_table_cursor iterator; } iteration;

	object_iterator_new(&iteration.iterator, NONE, 0);
	for (iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator); iteration.object;
		iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator))
	{
		if ((1 << iteration.object->placement_source) & 3)
		{
			long bit = first_bits[iteration.object->type] + iteration.object->placement_index;

			existing.bits[bit >> 5] |= 1 << (bit & 0x1f);
		}
	}

	for (type = 0; type < k_object_type_count; type++)
	{
		s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);
		s_object_type_placement_view *palette_definition = OBJECT_TYPE_PLACEMENT(type);

		if (definition->scenario_datums_offset == NONE || definition->scenario_palette_offset == NONE)
			continue;

		long size;
		s_scenario_block *block = scenario_get_placement_block(scenario, type, &size);
		s_scenario_block *palette = (s_scenario_block *)((byte *)scenario + palette_definition->scenario_palette_offset);
		long first_bit = first_bits[type];

		objects_collect_garbage();
		loop_compact((s_loop_allocator *)g_object_memory);
		for (long i = 0; i < block->count; i++)
		{
			long bit = first_bit + i;

			if (existing.bits[bit >> 5] & (1 << (bit & 0x1f)))
				continue;

			s_scenario_object_placement *datum = (s_scenario_object_placement *)(block->elements + i * size);

			if (datum->name_index != NONE)
				continue;

			s_scenario_palette_entry *entry = scenario_get_placement_palette_entry(datum, g_scenario);

			if (entry && entry->tag_index != NONE && object_placement_can_persist(datum->type, entry->tag_index))
				continue;
			if (object_placement_is_bsp_eligible(datum, false))
			{
				object_create_from_scenario(datum, type, i, palette, true, true);
				objects_collect_garbage();
			}
		}
	}
}

// Reports placement progress and creates objects for the loaded BSP when the game state allows it.
// @retail 0xd4e30
void object_placement_on_bsp_load(void)
{
	loading_progress_begin("placing objects on bsp");
	if (!g_cutscene_globals || !((byte *)g_cutscene_globals)[5] || !((byte *)g_cutscene_globals)[7])
		object_placement_spawn_missing_bsp_objects();
	loading_progress_end();
}
