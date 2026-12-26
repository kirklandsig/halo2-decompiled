// @flags /O2 /Ob1 /arch:SSE /Gr
/* The scenario supplies placements and palettes for each object type. Map loading creates persistent
   objects, and BSP switches hide, restore or replace objects as sections change. */

#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_iterator.h"
#include "loop_allocator.h"
#include <string.h>

#include "scenario_object_placement.h"
#include "record_pool.h"
#include "scenario_placement_setup.h"
#include "object_default_placement.h"
#include "cutscene_state.h"
#include "object_lifecycle.h"
#include "multiplayer_score_tracking.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "euler_vector_conversion.h"
#include "color_conversion.h"
#include "trigger_volumes.h"

typedef long string_handle;

/* Values of g_current_game->game_type and g_current_game->simulation_mode. */
enum
{
	_game_state_multiplayer = 2,
	_simulation_distributed_client = 4
};

enum e_scenario_bsp_policy
{
	_scenario_bsp_policy_default = 0,
	_scenario_bsp_policy_allow_transitions = 1,
	_scenario_bsp_policy_bsp_mask = 2
};

enum e_object_bsp_policy
{
	_object_bsp_policy_allow_transitions = 0,
	_object_bsp_policy_origin_bsp = 1,
	_object_bsp_policy_bsp_mask = 2
};

enum
{
	k_multiplayer_all_engines_mask = 0x7f,
	k_placement_tint_color_count = 4,
	k_scenario_placement_tinted_datum_size = 0x4c,
	k_scenario_object_bit_word_count = 0xa2
};

/* Sources 0 and 1 refer to scenario placements. */
#define k_scenario_placement_source_mask 3

/* Flags and bit positions in s_scenario_object_placement::flags. */
#define k_scenario_placement_skip_automatic_flag 1
#define k_scenario_placement_skip_creation_bit 6
#define k_scenario_placement_physics_at_rest_bit 8

/* Bit positions and mask in s_scenario_object_placement::multiplayer_flags. */
#define k_multiplayer_flag_capture_the_flag 1
#define k_multiplayer_bit_slayer 1
#define k_multiplayer_bit_oddball 2
#define k_multiplayer_bit_king_of_the_hill 3
#define k_multiplayer_bit_juggernaut 4
#define k_multiplayer_bit_territories 5
#define k_multiplayer_bit_assault 6

/* Flag in s_object_placement_data::flags that starts the object's physics at rest. */
#define k_placement_data_physics_at_rest_flag 8

/* Flag masks in s_placement_object::flag_bits. */
#define k_object_hidden_flag 0x80
#define k_object_hidden_by_bsp_flag 0x8000000

/* Each type definition gives the offsets of its placement and palette blocks in the scenario. */
struct s_object_type_placement_view
{
	byte unknown00[0xa];
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
};

struct s_scenario_block
{
	long count;
	byte *elements;
};

/* The cluster reference block starts at scenario offset 0x380. */
struct s_scenario_transition_volumes_view
{
	byte unknown000[0x380];
	s_scenario_block bsp_transition_volumes;
};

/* The scenario groups placements by object type. */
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
	dword tint_colors[k_placement_tint_color_count];
	byte unknown4c[0x5a - 0x4c];
	word multiplayer_flags;
};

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

long g_object_placement_limit_table[k_object_type_count] = { 0x80, 0x100, 0x80, 0x100, 0, 0, 0x7d0, 0x190, 0x64, 0x1f4, 0x100, 0x400, 0x80 };

#define OBJECT_TYPE_PLACEMENT(type) ((s_object_type_placement_view *)g_object_type_definition_table[type])
struct s_object_globals;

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

/* Return NULL if the placement index falls outside the block for this type. */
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

/* Bipeds, vehicles, weapons, equipment, garbage, machines, controls, crates and creatures can persist
   by type alone. Unnamed scenery needs a model with damage data. */
// @retail 0xd5990 standard
bool object_placement_can_persist(long type, long tag_index)
{
	dword type_mask = 1 << type;
	bool result = (type_mask & k_object_persistent_placement_mask) != 0;

	if (!result && (type_mask & k_object_scenery_flag))
	{
		s_object_definition *definition = (s_object_definition *)g_tag_instances[tag_index & 0xffff].bytes;

		if (definition)
		{
			long model_index = definition->model_tag_index;

			if (model_index != NONE)
				result = ((s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes)->damage_info_count > 0;
		}
	}
	return result;
}

/* The placement type selects the palette. Return NULL if the type, palette or entry is missing. */
// @retail 0xd58a0
s_scenario_palette_entry *scenario_get_placement_palette_entry(s_scenario_object_placement const *datum, void *scenario)
{
	s_scenario_palette_entry *result = NULL;

	if (datum->palette_index != NONE)
	{
		long palette_index = datum->palette_index;
		long type = datum->type;

		if (PIN(type, 0, k_object_type_count - 1) == type)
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

/* Translate the scenario BSP policy into the object's policy. The default policy depends on placement
   source and object type. */
// @retail 0xd5a70
long object_placement_get_bsp_policy(s_scenario_object_placement const *datum)
{
	long result = NONE;

	switch (datum->bsp_policy)
	{
	case _scenario_bsp_policy_default:
		switch (datum->source)
		{
		case 0:
			result = _object_bsp_policy_origin_bsp;
			break;
		case 1:
			if (datum->origin_bsp_index == NONE || ((1 << datum->type) & k_object_units_items_crates_creatures_mask))
				result = _object_bsp_policy_allow_transitions;
			else
				result = _object_bsp_policy_origin_bsp;
			break;
		}
		break;
	case _scenario_bsp_policy_allow_transitions:
		result = _object_bsp_policy_allow_transitions;
		break;
	case _scenario_bsp_policy_bsp_mask:
		result = _object_bsp_policy_bsp_mask;
		break;
	}
	return result;
}

/* Map load includes named objects, persistent objects and any placement not restricted to its origin
   BSP. Placements marked to skip automatic creation are excluded. */
// @retail 0xd59f0
bool object_placement_is_map_spawn(s_scenario_object_placement const *datum)
{
	bool creatable = !(datum->flags & k_scenario_placement_skip_automatic_flag);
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

	bool global = datum->name_index != NONE || object_placement_get_bsp_policy(datum) != _object_bsp_policy_origin_bsp;

	return creatable && (persistent || global);
}

/* Creation on demand bypasses the automatic placement flag. An explicit BSP mask still applies. */
// @retail 0xd5910
bool object_placement_can_spawn_here(s_scenario_object_placement const *datum, bool force)
{
	bool creatable = !(datum->flags & k_scenario_placement_skip_automatic_flag);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (datum->bsp_policy != _scenario_bsp_policy_bsp_mask)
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

/* Two binary searches use the BSP pair as a key to select a range of trigger volume references. */
struct s_bsp_transition_volume_reference
{
	long key;
	short trigger_volume_index;
	short unknown06;
};

typedef bool (__stdcall *t_transition_lower_compare)(s_bsp_transition_volume_reference const *, long);
typedef bool (__stdcall *t_transition_upper_compare)(long, s_bsp_transition_volume_reference const *);

// @retail 0xd5350
bool __stdcall bsp_transition_reference_less_than_key(s_bsp_transition_volume_reference const *reference, long key)
{
	return reference->key < key;
}

/* Despite the reversed arguments, both comparisons test whether the stored key is smaller. */
// @retail 0xd5370
bool __stdcall bsp_transition_reference_less_than_key_reversed(long key, s_bsp_transition_volume_reference const *reference)
{
	return reference->key < key;
}

// @retail 0xd5ac0
s_bsp_transition_volume_reference *bsp_transition_lower_bound(s_bsp_transition_volume_reference *first,
	s_bsp_transition_volume_reference *last, long const *key,
	t_transition_lower_compare compare)
{
	long count = last - first;

	while (count > 0)
	{
		long half = count / 2;
		s_bsp_transition_volume_reference *middle = first + half;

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

/* This search advances past keys greater than or equal to the requested key. Its result can
   include other BSP pairs in the range or leave the range empty. */
// @retail 0xd5b10
s_bsp_transition_volume_reference *bsp_transition_upper_bound(s_bsp_transition_volume_reference *first,
	s_bsp_transition_volume_reference *last, long const *key,
	t_transition_upper_compare compare)
{
	long count = last - first;

	while (count > 0)
	{
		long half = count / 2;
		s_bsp_transition_volume_reference *middle = first + half;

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

/* The object's bounds center must lie in one of the trigger volumes in the selected range.
   If the range has no volume index other than NONE, the object can cross anywhere. */
// @retail 0xd5390
bool object_can_use_bsp_transition(long object_index, long key)
{
	s_scenario_transition_volumes_view *scenario = (s_scenario_transition_volumes_view *)g_scenario;
	bool listed = false;
	bool result = false;

	if (scenario->bsp_transition_volumes.count > 0)
	{
		s_bsp_transition_volume_reference *first = (s_bsp_transition_volume_reference *)scenario->bsp_transition_volumes.elements;
		s_bsp_transition_volume_reference *last = first + scenario->bsp_transition_volumes.count;
		s_bsp_transition_volume_reference *lower =
			bsp_transition_lower_bound(first, last, &key, bsp_transition_reference_less_than_key);
		s_bsp_transition_volume_reference *upper =
			bsp_transition_upper_bound(first, last, &key, bsp_transition_reference_less_than_key_reversed);
		s_record_pool *objects = g_object_headers;

		for (s_bsp_transition_volume_reference *reference = lower; !result && reference < upper; reference++)
		{
			if (reference->trigger_volume_index != NONE)
			{
				result = false;
				listed = true;
				long trigger_volume_index = reference->trigger_volume_index;

				if (object_index != NONE &&
					trigger_volume_contains_point(trigger_volume_index,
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

/* The larger BSP index occupies the upper 16 bits of the key so both directions use the same
   references. */
// @retail 0xd5460
bool object_placement_can_cross_bsp(short previous_bsp_index, short bsp_index, long object_index)
{
	bool result = false;

	if (bsp_index != NONE)
	{
		char object_bsp_index = PLACEMENT_OBJECT(object_index)->bsp_index;

		if (previous_bsp_index != object_bsp_index)
			previous_bsp_index = PLACEMENT_OBJECT(object_index)->bsp_index;

		long to_bsp = bsp_index;
		long from_bsp = previous_bsp_index;
		long low = MIN(from_bsp, to_bsp);
		long high = MAX(from_bsp, to_bsp);

		result = object_bsp_index == bsp_index || object_bsp_index == NONE ||
			object_can_use_bsp_transition(object_index, (high << 16) | (low & 0xffff));
	}
	return result;
}

/* The object's policy selects the transition test. Only the origin and mask tests use the
   scenario placement, which can be absent for objects from other sources. */
// @retail 0xd54e0
bool object_placement_can_stay(long object_index, s_scenario_object_placement const *datum, short bsp_index, short previous_bsp_index)
{
	bool result = false;

	switch (PLACEMENT_OBJECT(object_index)->bsp_policy)
	{
	case _object_bsp_policy_allow_transitions:
		result = object_placement_can_cross_bsp(previous_bsp_index, bsp_index, object_index);
		break;
	case _object_bsp_policy_origin_bsp:
		result = bsp_index == datum->origin_bsp_index;
		break;
	case _object_bsp_policy_bsp_mask:
		result = ((1 << bsp_index) & datum->bsp_mask) != 0;
		break;
	case NONE:
		result = false;
		break;
	}
	return result;
}

__forceinline void object_placement_unhide(long object_index)
{
	s_placement_object *object = PLACEMENT_OBJECT(object_index);

	object->flags.hidden = false;
	if (!TEST_FIELD_BIT(object->flags.is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
		object_add_to_clusters(object_index, 0);
}

/* Hide persistent objects for later reuse. On a distributed client, objects attached to the simulation
   are exempt from deletion. */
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
		*flags |= k_object_hidden_flag;
		current->flag_bits |= k_object_hidden_by_bsp_flag;
	}
	else
	{
		bool attached = false;

		if (g_current_game->simulation_mode == _simulation_distributed_client)
			attached = object->simulation_index != NONE;
		if (!attached)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
	}
}

/* Unhide an object that a BSP switch hid and assign it to the loaded structure. */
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

struct s_placement_object_iterator
{
	s_placement_object *object;
	s_object_table_cursor iterator;
};

/* Objects tied to players stay through a switch. Only objects hidden by a previous switch can become
   visible again here. */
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

			s_scenario_object_placement *datum = ((1 << iteration.object->placement_source) & k_scenario_placement_source_mask) ?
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

/* Build placement data from the palette tag and scenario overrides. For scenery, a multiplayer game
   type mask can override the usual creation flag. */
// @retail 0xd5060
bool object_placement_build_from_scenario(s_scenario_block *palette, long type, long placement_index,
	s_scenario_object_placement const *datum, bool start_at_rest, s_object_placement_data *data)
{
	bool create = !((datum->flags >> k_scenario_placement_skip_creation_bit) & 1);
	bool result = false;
	s_object_type_placement_view *definition = OBJECT_TYPE_PLACEMENT(type);

	/* In multiplayer, a non-default scenery mask overrides the scenario creation flag. */
	if (type == _object_kind_scenery && g_current_game->game_type == _game_state_multiplayer)
	{
		word multiplayer_flags = datum->multiplayer_flags;

		if (multiplayer_flags != 0 && multiplayer_flags != k_multiplayer_all_engines_mask)
		{
			switch (g_current_game->engine_index)
			{
			case _match_engine_capture_the_flag:
				create = (byte)datum->multiplayer_flags & k_multiplayer_flag_capture_the_flag;
				break;
			case _match_engine_slayer:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_slayer) & 1;
				break;
			case _match_engine_oddball:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_oddball) & 1;
				break;
			case _match_engine_king_of_the_hill:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_king_of_the_hill) & 1;
				break;
			case _match_engine_juggernaut:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_juggernaut) & 1;
				break;
			case _match_engine_territories:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_territories) & 1;
				break;
			case _match_engine_assault:
				create = ((byte)multiplayer_flags >> k_multiplayer_bit_assault) & 1;
				break;
			}
		}
	}

	if (create && definition && datum->palette_index != NONE &&
		PIN(datum->palette_index, 0, palette->count - 1) == datum->palette_index)
	{
		s_scenario_palette_entry *entry = &((s_scenario_palette_entry *)palette->elements)[datum->palette_index];
		long tag_index = entry->tag_index;

		/* Copy the placement transform, resolved BSP policy and optional variant and tint colors. */
		if (tag_index != NONE)
		{
			object_placement_set_defaults(data, entry->tag_index, NONE, NULL);
			data->position = datum->position;
			data->scale = datum->scale > 0.0f ? datum->scale : 1.0f;
			vector3f const *rotation = &datum->rotation;
			vector3f const *const &kept = rotation; /* Written this way to match the original's code. */

			angles_get_forward_and_up(kept, &data->forward, &data->up);
			data->signed_bsp_policy = (char)object_placement_get_bsp_policy(datum);
			result = true;
			if (((1 << type) & k_object_units_weapons_scenery_crates_mask) &&
				(word)definition->scenario_datum_size >= k_scenario_placement_tinted_datum_size)
			{
				data->model_variant_override = datum->model_choice_id;
				data->tint_mask = datum->tint_mask;
				for (long i = 0; i < k_placement_tint_color_count; i++)
					unpack_color3f(datum->tint_colors[i], &data->tint_colors[i]);
			}
		}

		/* Record the placement identifier and whether the object starts with physics at rest. */
		data->unique_id = datum->unique_id;
		data->origin_bsp_type_source = *(long *)&datum->origin_bsp_index;
		if (start_at_rest && ((1 << datum->type) & k_object_units_machines_crates_creatures_mask))
			data->flags |= k_placement_data_physics_at_rest_flag;
		else if (((byte)(datum->flags >> k_scenario_placement_physics_at_rest_bit) & 1))
			data->flags |= k_placement_data_physics_at_rest_flag;
		else
			data->flags &= ~k_placement_data_physics_at_rest_flag;
		data->scenario_index = placement_index;
	}
	return result;
}

/* The caller can skip objects whose unique identifiers are already present. */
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

/* The placement limits reserve one bit for each of 5,176 possible objects across all types. */
struct s_scenario_object_bits
{
	dword bits[k_scenario_object_bit_word_count];

	void clear()
	{
		memset(bits, 0, sizeof(bits));
	}
};

/* This repeats object_placement_can_spawn_here for the pass that fills missing BSP placements. */
PRIVATE __forceinline bool object_placement_is_bsp_eligible(s_scenario_object_placement const *datum, bool force)
{
	bool creatable = !(datum->flags & k_scenario_placement_skip_automatic_flag);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (datum->bsp_policy != _scenario_bsp_policy_bsp_mask)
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

/* Mark existing placements by type and index before spawning missing objects for the new BSP. Named and
   persistent objects belong to the map load. */
// @retail 0xd5640
void object_placement_spawn_missing_bsp_objects()
{
	void *scenario = g_scenario;
	long first_bits[k_object_type_count];
	s_scenario_object_bits existing;
	long type;

	/* Assign each object type a slice of the placement bit vector. */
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

	/* Mark every scenario placement that already exists in the world. */
	struct
	{
		s_placement_object *object;
		s_object_table_cursor iterator;
	} iteration;

	object_iterator_new(&iteration.iterator, NONE, 0);
	for (iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator); iteration.object;
		iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator))
	{
		if ((1 << iteration.object->placement_source) & k_scenario_placement_source_mask)
		{
			long bit = first_bits[iteration.object->type] + iteration.object->placement_index;

			existing.bits[bit >> 5] |= 1 << (bit & 0x1f);
		}
	}

	/* Spawn eligible non-persistent, unnamed placements that are missing for the loaded BSP. */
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

/* Skip placement only when a cutscene is playing and has disabled object placement. */
// @retail 0xd4e30
void object_placement_on_bsp_load(void)
{
	loading_progress_begin("placing objects on bsp");
	if (!g_cutscene_globals || !((byte *)g_cutscene_globals)[5] || !((byte *)g_cutscene_globals)[7])
		object_placement_spawn_missing_bsp_objects();
	loading_progress_end();
}
