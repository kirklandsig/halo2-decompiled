// @flags /O2 /Ob1 /arch:SSE /Gr
/* Creates the objects that the scenario, the data of a map, places in the world. Hides, restores or deletes
   them when the game switches between structure BSPs, the sections of a map. One BSP is loaded at a time.
   A placement describes one object in the map. It selects the object's tag through a palette, the list of
   tags for its object type. Only some object types have placements.
   Map loading creates named objects, persistent objects and objects that are not bound to their origin BSP.
   Loading a BSP creates its other objects. A BSP switch hides named and persistent objects that cannot stay.
   It deletes the others that cannot stay unless they are replicated on a distributed client.
   object_placement_can_persist tells which objects are persistent.
   Trigger volumes can limit which objects cross from one BSP to another.
   Start at object_placement_spawn_map_objects, object_placement_on_bsp_change and object_placement_on_bsp_load. */

#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "object_datum.h"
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
#include "scenario_placement_setup.h"
#include "object_base_type.h"
#include "object_dispatch.h"
#include "game_loop.h"
#include "layout_checks.h"
#include "cutscene_state.h"
#include "object_lifecycle.h"
#include "loading_progress.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "euler_vector_conversion.h"
#include "color_conversion.h"
#include "trigger_volumes.h"
#include "value_limits.h"

// The sources whose objects come from a scenario placement. Only _placement_source_with_origin_bsp includes the
// origin BSP when comparing placement identifiers.
enum
{
	k_scenario_placement_source_mask =
		(1 << _placement_source_with_origin_bsp) | (1 << _placement_source_ignoring_origin_bsp)
};

/* Which BSPs a placement may spawn in, as the scenario numbers it (s_scenario_object_placement::bsp_policy). */
enum e_scenario_bsp_policy
{
	_scenario_bsp_policy_default = 0,
	_scenario_bsp_policy_allow_transitions = 1,
	_scenario_bsp_policy_bsp_mask = 2
};

/* Which BSPs a live object may stay in, as the object numbers it (s_placement_object::bsp_policy). */
enum e_object_bsp_policy
{
	_object_bsp_policy_allow_transitions = 0,
	_object_bsp_policy_origin_bsp = 1,
	_object_bsp_policy_bsp_mask = 2
};

enum
{
	/* The seven engine bits of s_scenario_object_placement::multiplayer_flags. */
	k_multiplayer_all_engines_mask = 0x7f,

	/* The two BSP indices in s_bsp_transition_volume_reference::key. */
	k_transition_bsp_shift = 16,
	k_transition_bsp_mask = 0xffff,

	/* The bits of s_scenario_object_bits, one for each placement that a map can have. */
	k_scenario_placement_limit = 5176,
	k_placement_word_shift = 5,
	k_placement_word_mask = 0x1f,
	k_scenario_object_bit_word_count = (k_scenario_placement_limit + k_placement_word_mask) >> k_placement_word_shift
};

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

/* Flag in s_placement_object::flag_bits for an object that a BSP switch took out of the world. */
#define k_object_hidden_by_bsp_flag 0x8000000

// The fields of a live object that placement uses. is_removed_from_world is independent of the hidden bit used by
// object_or_parent_hidden.
struct s_placement_object
{
	long tag_index;
	union
	{
		struct
		{
			dword unknown0 : 7;
			dword is_removed_from_world : 1;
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
	long replication_entity_index;
};

CHECK_OFFSET(s_placement_object, placement_index, 0x1a);
CHECK_OFFSET(s_placement_object, placement_source, 0xab);
CHECK_OFFSET(s_placement_object, bsp_policy, 0xb0);
CHECK_OFFSET(s_placement_object, replication_entity_index, 0xd4);

// The object pool slot of an object, with the view above.
struct s_placement_object_header
{
	byte unknown00[8];
	s_placement_object *object;
};
CHECK_SIZE(s_placement_object_header, sizeof(s_object_header_datum));

#define PLACEMENT_OBJECT(index) \
	(((s_placement_object_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].object)

// Maximum placements per map in object kind order. Their sum is k_scenario_placement_limit.
long g_object_placement_limit_table[k_object_type_count] =
{
	128,  // bipeds
	256,  // vehicles
	128,  // weapons
	256,  // equipment
	0,    // garbage
	0,    // projectiles
	2000, // scenery
	400,  // machines
	100,  // controls
	500,  // light fixtures
	256,  // sound scenery
	1024, // crates
	128   // creatures
};

// Returns the scenario's block of placements for an object type and writes the size of one placement.
PRIVATE inline s_scenario_block *scenario_get_placement_block(void *scenario, long type, long *datum_size)
{
	s_object_type_definition *definition = g_object_type_definition_table[type];

	*datum_size = definition->scenario_datum_size;
	return (s_scenario_block *)((byte *)scenario + definition->scenario_datums_offset);
}

/* Returns the placement by type and index, or NULL for a missing block or invalid placement index. */
// @retail 0xd5260
s_scenario_object_placement *scenario_lookup_spawn_record(long type, long index)
{
	s_scenario_object_placement *result = NULL;

	// Keep both table reads here so the compiler can use the original lookup order.
	if (g_object_type_definition_table[type]->scenario_datums_offset != NONE &&
		g_object_type_definition_table[type]->scenario_palette_offset != NONE)
	{
		long placement_size = g_object_type_definition_table[type]->scenario_datum_size;
		s_scenario_block *block = (s_scenario_block *)
			((byte *)g_scenario + g_object_type_definition_table[type]->scenario_datums_offset);

		if (PIN(index, 0, block->count - 1) == index)
			result = (s_scenario_object_placement *)(block->elements + placement_size * index);
	}
	return result;
}

// Returns true if a BSP switch hides an unnamed object instead of deleting it when it cannot stay.
// Units, items, machines, controls, crates and creatures qualify by type alone.
// Scenery needs a model with damage data.
// @retail 0xd5990 standard
bool object_placement_can_persist(long type, long tag_index)
{
	dword type_mask = 1 << type;
	bool result = (type_mask & k_object_persistent_placement_mask) != 0;

	if (!result && (type_mask & k_object_scenery_flag))
	{
		s_object_definition *definition = (s_object_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

		if (definition)
		{
			long model_index = definition->model_tag_index;

			if (model_index != NONE)
				result =
					((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->damage_info_count > 0;
		}
	}
	return result;
}

/* Returns the entry that names the placement's tag in the palette for its object type.
   A bad index or missing palette gives NULL. The entry's tag index can be NONE. */
// @retail 0xd58a0
s_scenario_palette_entry *scenario_get_placement_palette_entry(s_scenario_object_placement const *record, void *scenario)
{
	s_scenario_palette_entry *result = NULL;

	if (record->palette_index != NONE)
	{
		long palette_index = record->palette_index;
		long type = record->type;

		if (PIN(type, 0, k_object_type_count - 1) == type)
		{
			short offset = g_object_type_definition_table[type]->scenario_palette_offset;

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

/* Translates the scenario's BSP policy into the object's policy. The default depends on
   the source, object type and origin BSP. Returns NONE for an unknown policy or an unknown
   source under the default policy. Explicit policies do not check the source. */
// @retail 0xd5a70
long object_placement_get_bsp_policy(s_scenario_object_placement const *record)
{
	long result = NONE;

	switch (record->bsp_policy)
	{
	case _scenario_bsp_policy_default:
		switch (record->source)
		{
		case _placement_source_with_origin_bsp:
			result = _object_bsp_policy_origin_bsp;
			break;
		case _placement_source_ignoring_origin_bsp:
			if (record->origin_bsp_index == NONE || ((1 << record->type) & k_object_units_items_crates_creatures_mask))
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

/* Returns true if the placement qualifies for automatic creation at map load. Its flags must not skip
   automatic creation. It must also be named, be persistent or have a policy that differs from
   _object_bsp_policy_origin_bsp. An explicit BSP mask qualifies even if it lists only the origin BSP.
   The caller can still skip an existing object, and creation can fail. */
// @retail 0xd59f0
bool object_placement_is_map_spawn(s_scenario_object_placement const *record)
{
	bool creatable = !(record->flags & k_scenario_placement_skip_automatic_flag);
	short name_index = record->name_index;
	bool persistent = false;

	if (name_index != NONE)
	{
		persistent = true;
	}
	else
	{
		s_scenario_palette_entry *entry = scenario_get_placement_palette_entry(record, g_scenario);

		if (entry && entry->tag_index != NONE)
			persistent = object_placement_can_persist(record->type, entry->tag_index);
	}

	bool named_or_not_origin_only = record->name_index != NONE ||
		object_placement_get_bsp_policy(record) != _object_bsp_policy_origin_bsp;

	return creatable && (persistent || named_or_not_origin_only);
}

/* Returns true if the placement can spawn in the loaded BSP. The physics library passes force when
   rebuilding its scenery map to bypass the first automatic creation check. The BSP restrictions and
   the automatic creation check in the map load test still apply. */
// @retail 0xd5910
bool object_placement_can_spawn_here(s_scenario_object_placement const *record, bool force)
{
	bool creatable = !(record->flags & k_scenario_placement_skip_automatic_flag);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (record->bsp_policy != _scenario_bsp_policy_bsp_mask)
		{
			bool in_origin_or_unrestricted = record->origin_bsp_index == NONE ||
				record->origin_bsp_index == g_scenario_loaded_structure;
			bool named_or_map_spawn = record->name_index != NONE || object_placement_is_map_spawn(record);

			if (in_origin_or_unrestricted || named_or_map_spawn)
				return true;
			return false;
		}
		result = (record->bsp_mask & (1 << g_scenario_loaded_structure)) != 0;
	}
	return result;
}

/* Links a pair of BSPs to a trigger volume in which objects can cross between them. The volume index can be
   NONE. The higher BSP index occupies the upper half of key and the lower index the lower half.
   The search for a pair can include other BSP pairs or come out empty. bsp_transition_upper_bound tells why. */
struct s_bsp_transition_volume_reference
{
	long key;
	short trigger_volume_index;
	short unknown06;
};
CHECK_SIZE(s_bsp_transition_volume_reference, 8);

typedef bool (__stdcall *t_transition_lower_compare)(s_bsp_transition_volume_reference const *, long);
typedef bool (__stdcall *t_transition_upper_compare)(long, s_bsp_transition_volume_reference const *);

// Tests whether the stored key is smaller than the requested key, for bsp_transition_lower_bound.
// @retail 0xd5350
bool __stdcall bsp_transition_reference_less_than_key(s_bsp_transition_volume_reference const *reference, long key)
{
	return reference->key < key;
}

/* Returns true if the stored key is smaller than the requested key. bsp_transition_upper_bound passes
   the arguments in reverse order, but this comparison still tests the stored key against the requested key. */
// @retail 0xd5370
bool __stdcall bsp_transition_reference_less_than_key_reversed(long key, s_bsp_transition_volume_reference const *reference)
{
	return reference->key < key;
}

// Returns the first reference whose key is not smaller than the requested key, or last without one.
// The references are sorted by key.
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

/* Gives the end of the range of references to test. That should be the first larger key, but the reversed
   comparison makes the search advance past keys greater than or equal to the requested key. In a sorted
   table it returns last if the middle reference has such a key and first otherwise. The range can
   therefore include other BSP pairs or be empty. */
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

/* Tests whether an object may cross between the two BSPs of a key. The center of its bounds must lie in one
   of the trigger volumes in the selected range. If the range has no volume index other than NONE, the object
   can cross anywhere. */
// @retail 0xd5390
bool object_can_use_bsp_transition(long object_index, long key)
{
	s_loaded_scenario *scenario = g_scenario;
	bool listed = false;
	bool result = false;

	if (scenario->bsp_transition_volume_count > 0)
	{
		s_bsp_transition_volume_reference *first = scenario->bsp_transition_volumes;
		s_bsp_transition_volume_reference *last = first + scenario->bsp_transition_volume_count;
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
						&((s_object_header_datum *)objects->data)
							[object_index & k_object_pool_index_mask].object->bounds_center))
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

// Returns true if the object can enter the requested BSP. A destination of NONE fails.
// The object's own BSP is the departure point. If it is NONE or already matches the destination,
// the object passes without a volume test. Otherwise both directions use the same volume references.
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
			object_can_use_bsp_transition(object_index, (high << k_transition_bsp_shift) | (low & k_transition_bsp_mask));
	}
	return result;
}

/* Returns true if the object's policy lets it stay when the BSP changes. The caller must supply the
   scenario placement for the origin and mask tests. Other policies accept NULL, since objects from
   other sources can have no scenario placement. */
// @retail 0xd54e0
bool object_placement_can_stay(long object_index, s_scenario_object_placement const *record,
	short bsp_index, short previous_bsp_index)
{
	bool result = false;

	switch (PLACEMENT_OBJECT(object_index)->bsp_policy)
	{
	case _object_bsp_policy_allow_transitions:
		result = object_placement_can_cross_bsp(previous_bsp_index, bsp_index, object_index);
		break;
	case _object_bsp_policy_origin_bsp:
		result = bsp_index == record->origin_bsp_index;
		break;
	case _object_bsp_policy_bsp_mask:
		result = ((1 << bsp_index) & record->bsp_mask) != 0;
		break;
	case NONE:
		result = false;
		break;
	}
	return result;
}

// Clears the flag that keeps the object out of the world.
// If a structure is loaded and the object is outside the clusters, adds it to the clusters.
__forceinline void object_placement_unhide(long object_index)
{
	s_placement_object *object = PLACEMENT_OBJECT(object_index);

	object->flags.is_removed_from_world = false;
	if (!TEST_FIELD_BIT(object->flags.is_in_clusters) && g_object_globals && g_object_globals->structure_loaded)
		object_add_to_clusters(object_index, 0);
}

/* Hides named or persistent objects for later restoration and deletes others with their children.
   Distributed clients spare replicated objects and detach replicated children before deletion. */
// @retail 0xd52b0
void object_placement_hide_or_delete(long object_index)
{
	s_record_pool *objects = g_object_headers;
	s_placement_object *object = PLACEMENT_OBJECT(object_index);
	bool persistent = object->name_index != NONE || object_placement_can_persist(object->type, object->tag_index);

	if (persistent)
	{
		s_placement_object *current =
			((s_placement_object_header *)objects->data)[object_index & k_object_pool_index_mask].object;

		object_make_inactive(object_index);
		if (TEST_FIELD_BIT(current->flags.is_in_clusters))
			object_remove_from_clusters(object_index);
		dword *flags = &current->flag_bits;
		*flags |= (long)k_object_removed_from_world_flag;
		current->flag_bits |= k_object_hidden_by_bsp_flag;
	}
	else
	{
		bool replicated = false;

		if (g_current_game->simulation_mode == _simulation_distributed_client)
			replicated = object->replication_entity_index != NONE;
		if (!replicated)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
	}
}

/* Puts an object that a BSP switch hid back into the world and assigns it to the loaded BSP. Leaves all
   other objects alone. The hidden bit used by object_or_parent_hidden stays unchanged.
   The return to the clusters can request deletion of the object. This happens if it fails the active cluster
   test and is marked for deletion on deactivation, unless it is a client copy. Always-active objects pass
   the test. Machines can supply their own result. */
// @retail 0xd4ff0
void object_placement_restore_hidden(long object_index)
{
	s_placement_object *object = PLACEMENT_OBJECT(object_index);

	if (TEST_FIELD_BIT(object->flags.is_removed_from_world) && TEST_FIELD_BIT(object->flags.hidden_by_bsp))
	{
		object_placement_unhide(object_index);
		object->flags.hidden_by_bsp = false;
		object->bsp_index = (char)g_scenario_loaded_structure;
	}
}

// A walk over all objects. object is the current one, or NULL at the end.
struct s_placement_object_iterator
{
	s_placement_object *object;
	s_object_table_cursor iterator;
};

/* Keeps, hides, deletes or restores objects before a BSP change. The walk skips children and
   objects without a placement source. Objects tied to players stay. Restoration brings back
   only what a previous switch took out of the world. */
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

			// Only objects that come from a scenario placement have a record. For other sources it is NULL.
			s_scenario_object_placement *record =
				((1 << iteration.object->placement_source) & k_scenario_placement_source_mask) ?
					scenario_lookup_spawn_record(iteration.object->type, iteration.object->placement_index) : NULL;
			bool removed_from_world = TEST_FIELD_BIT(iteration.object->flags.is_removed_from_world);
			bool hidden_by_switch = TEST_FIELD_BIT(iteration.object->flags.hidden_by_bsp);
			long object_index = iteration.iterator.object_index;
			bool stays = object_placement_can_stay(object_index, record, bsp_index, previous_bsp_index);
			bool keep = object_is_tied_to_player(object_index) ? true : stays;

			// Objects removed for other reasons stay out of the world even when their BSP index changes below.
			if (removed_from_world)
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

// Builds creation data from the palette tag and scenario overrides. Returns true on success.
// Returns false if creation is disabled or the type definition, palette entry or tag is missing.
// If only the tag is missing, still writes the identifier, placement index and physics-at-rest flag.
// @retail 0xd5060
bool object_placement_build_from_scenario(s_scenario_block *palette, long type, long placement_index,
	s_scenario_object_placement const *record, bool start_at_rest, s_object_placement_data *placement)
{
	bool create = !((record->flags >> k_scenario_placement_skip_creation_bit) & 1);
	bool result = false;
	s_object_type_definition *definition = g_object_type_definition_table[type];

	/* A nondefault scenery mask overrides the creation flag for the multiplayer engines below. */
	if (type == _object_kind_scenery && g_current_game->game_mode == _game_mode_multiplayer)
	{
		word multiplayer_flags = record->multiplayer_flags;

		if (multiplayer_flags != 0 && multiplayer_flags != k_multiplayer_all_engines_mask)
		{
			switch (g_current_game->engine_index)
			{
			case _match_engine_capture_the_flag:
				create = (byte)record->multiplayer_flags & k_multiplayer_flag_capture_the_flag;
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

	if (create && definition && record->palette_index != NONE &&
		PIN(record->palette_index, 0, palette->count - 1) == record->palette_index)
	{
		s_scenario_palette_entry *entry = &((s_scenario_palette_entry *)palette->elements)[record->palette_index];
		long tag_index = entry->tag_index;

		// Without a tag, only the identifier, placement index and physics-at-rest flag change.
		if (tag_index != NONE)
		{
			object_placement_set_defaults(placement, entry->tag_index, NONE, NULL);
			placement->position = record->position;
			placement->scale = record->scale > 0.0f ? record->scale : 1.0f;
			vector3f const *rotation = &record->rotation;
			vector3f const *const &rotation_reference = rotation; /* Keep the reference to the pointer, to match the original's code. */

			angles_get_forward_and_up(rotation_reference, &placement->forward, &placement->up);
			placement->signed_bsp_policy = (char)object_placement_get_bsp_policy(record);
			result = true;

			// Only some placement records extend through the tint colors.
			if (((1 << type) & k_object_units_weapons_scenery_crates_mask) &&
				(word)definition->scenario_datum_size >= (long)offsetof(s_scenario_object_placement, type_specific))
			{
				placement->model_variant_override = record->model_choice_id;
				placement->tint_mask = record->tint_mask;
				for (long i = 0; i < k_placement_tint_color_count; i++)
					unpack_color3f(record->tint_colors[i], &placement->tint_colors[i]);
			}
		}

		// The last four bytes of the identifier hold the origin BSP, type and source.
		placement->unique_id = record->unique_id;
		placement->origin_bsp_type_source = record->origin_bsp_type_source;

		// The scenario can put any object at rest. The caller can request it for selected types.
		if (start_at_rest && ((1 << record->type) & k_object_units_machines_crates_creatures_mask))
			placement->flags |= (long)k_placement_at_rest_flag;
		else if (((byte)(record->flags >> k_scenario_placement_physics_at_rest_bit) & 1))
			placement->flags |= (long)k_placement_at_rest_flag;
		else
			placement->flags &= ~(long)k_placement_at_rest_flag;
		placement->scenario_placement_index = placement_index;
	}
	return result;
}

// Tries to create automatic placements that are named, persistent or unrestricted by an origin-only policy.
// Distributed clients leave replicated objects to the host. Occupied names always block creation.
// skip_existing also skips existing identifiers.
// @retail 0xd5560
void object_placement_spawn_map_objects(bool skip_existing)
{
	void *scenario = g_scenario;

	for (long type = 0; type < k_object_type_count; type++)
	{
		s_object_type_definition *definition = g_object_type_definition_table[type];
		// Keep the second lookup for the compiler to address the palette independently.
		s_object_type_definition *palette_definition = g_object_type_definition_table[type];

		if (definition->scenario_datums_offset != NONE && definition->scenario_palette_offset != NONE)
		{
			long placement_size;
			s_scenario_block *block = scenario_get_placement_block(scenario, type, &placement_size);
			s_scenario_block *palette = (s_scenario_block *)((byte *)scenario + palette_definition->scenario_palette_offset);

			for (short i = 0; i < block->count; i++)
			{
				s_scenario_object_placement *record = (s_scenario_object_placement *)(block->elements + i * placement_size);
				bool create = object_placement_is_map_spawn(record);

				if (skip_existing && object_find_by_identifier(&record->unique_id) != NONE)
					continue;
				if (create)
				{
					object_create_from_scenario(record, type, i, palette, true, true);
					objects_collect_garbage();
				}
			}
		}
	}
}

// One bit per placement, set if its object exists at the start of the BSP pass.
struct s_scenario_object_bits
{
	dword bits[k_scenario_object_bit_word_count];

	void clear()
	{
		memset(bits, 0, sizeof(bits));
	}
};

// Returns true if the placement can spawn in the loaded BSP.
// force bypasses only the initial automatic creation check.
// Under /Ob1 the BSP pass inlines this copy of object_placement_can_spawn_here to match the original's code.
PRIVATE __forceinline bool object_placement_is_bsp_eligible(s_scenario_object_placement const *record, bool force)
{
	bool creatable = !(record->flags & k_scenario_placement_skip_automatic_flag);
	bool result = false;

	if (creatable || (force & 1))
	{
		if (record->bsp_policy != _scenario_bsp_policy_bsp_mask)
		{
			bool in_origin_or_unrestricted = record->origin_bsp_index == NONE ||
				record->origin_bsp_index == g_scenario_loaded_structure;
			bool named_or_map_spawn = record->name_index != NONE || object_placement_is_map_spawn(record);

			if (in_origin_or_unrestricted || named_or_map_spawn)
				return true;
			return false;
		}
		result = (record->bsp_mask & (1 << g_scenario_loaded_structure)) != 0;
	}
	return result;
}

/* Tries to create missing, unnamed, nonpersistent objects eligible for the loaded BSP,
   including placements that qualified at map load. Tracks existing objects by type and index. */
// @retail 0xd5640
void object_placement_spawn_missing_bsp_objects()
{
	void *scenario = g_scenario;
	long first_bits[k_object_type_count];
	s_scenario_object_bits existing;
	long type;

	/* Assign each type with scenario placements and a palette a slice of the placement bit vector. */
	existing.clear();
	long bit_count = 0;
	for (type = 0; type < k_object_type_count; type++)
	{
		s_object_type_definition *definition = g_object_type_definition_table[type];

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
	s_placement_object_iterator iteration;

	object_iterator_new(&iteration.iterator, NONE, 0);
	for (iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator); iteration.object;
		iteration.object = (s_placement_object *)object_advance_walk(&iteration.iterator))
	{
		if ((1 << iteration.object->placement_source) & k_scenario_placement_source_mask)
		{
			long bit = first_bits[iteration.object->type] + iteration.object->placement_index;

			existing.bits[bit >> k_placement_word_shift] |= 1 << (bit & k_placement_word_mask);
		}
	}

	/* Spawn eligible non-persistent, unnamed placements that are missing for the loaded BSP. */
	for (type = 0; type < k_object_type_count; type++)
	{
		s_object_type_definition *definition = g_object_type_definition_table[type];
		// Keep the second lookup for the compiler to address the palette independently.
		s_object_type_definition *palette_definition = g_object_type_definition_table[type];

		if (definition->scenario_datums_offset == NONE || definition->scenario_palette_offset == NONE)
			continue;

		long placement_size;
		s_scenario_block *block = scenario_get_placement_block(scenario, type, &placement_size);
		s_scenario_block *palette = (s_scenario_block *)((byte *)scenario + palette_definition->scenario_palette_offset);
		long first_bit = first_bits[type];

		objects_collect_garbage();
		loop_compact((s_loop_allocator *)g_object_memory);
		for (long i = 0; i < block->count; i++)
		{
			long bit = first_bit + i;

			if (existing.bits[bit >> k_placement_word_shift] & (1 << (bit & k_placement_word_mask)))
				continue;

			s_scenario_object_placement *record = (s_scenario_object_placement *)(block->elements + i * placement_size);

			// Leave named and persistent objects to the map load.
			if (record->name_index != NONE)
				continue;

			s_scenario_palette_entry *entry = scenario_get_placement_palette_entry(record, g_scenario);

			if (entry && entry->tag_index != NONE && object_placement_can_persist(record->type, entry->tag_index))
				continue;
			if (object_placement_is_bsp_eligible(record, false))
			{
				object_create_from_scenario(record, type, i, palette, true, true);
				objects_collect_garbage();
			}
		}
	}
}

// Spawns missing scenario objects as the BSP loads unless a cutscene suppresses placement.
// @retail 0xd4e30
void object_placement_on_bsp_load(void)
{
	loading_progress_begin("placing objects on bsp");
	if (!g_cutscene_globals || !g_cutscene_globals->is_playing ||
		!g_cutscene_globals->skips_object_placement)
		object_placement_spawn_missing_bsp_objects();
	loading_progress_end();
}
