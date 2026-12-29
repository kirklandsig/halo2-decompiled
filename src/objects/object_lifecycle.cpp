// @flags /O2 /Gr
// Sets up and shuts down the object system, handles map changes and updates objects as clusters
// (regions of the level joined by portals) become active or inactive.
// The game tick starts its object updates at objects_run_tick_updates.
// Also reports weapon noise to the AI and records the time of the last loud shot.

#include "ai_clumps.h"
#include "cluster_marks_storage.h"
#include "loop_allocator.h"
#include "object_kinds.h"
#include "object_search_marks.h"
#include "object_datum.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "object_carrier_list.h"
#include "effects.h"
#include "object_lifecycle.h"
#include <string.h>

#include "flexible_chain.h"
#include "cloth_pool.h"
#include "liquids.h"
#include "record_pool.h"
#include "object_dispatch_sse.h"
#include "object_widgets.h"
#include "dynamic_lights.h"
#include "object_memory_and_update.h"
#include "object_base_type.h"
#include "moving_platforms.h"
#include "weapons.h"
#include "object_attachment.h"
#include "object_deletion.h"
#include "simulation_objects.h"
#include "game_physlib_world.h"
#include "ai_weapon_noise.h"
#include "object_type_linking.h"
#include "object_dispatch.h"
#include "game_subsystem_callbacks.h"
#include "game_state_memory.h"
#include "cluster_reference_lists.h"

enum
{
	k_object_memory_bytes = 0x100000,
	k_empty_index_byte = 0xff,
	_weapon_noise_loud = 2
};

// The dispose_type field of g_object_widget_type_table, seen as a record as large as s_widget_type.
// Adding one to a pointer then gives the dispose_type of the next widget type.
struct s_widget_dispose_entry
{
	void (*dispose)(void);
	byte unknown04[sizeof(s_widget_type) - sizeof(void *)];
};
CHECK_SIZE(s_widget_dispose_entry, sizeof(s_widget_type));

CHECK_OFFSET(s_loop_allocator, source, 0x24);
CHECK_SIZE(s_loop_allocator, 0x40);

#if GAME_BUILD // The PC version reads dispose_type in g_object_widget_type_table, so that no second copy can differ from it.
#define g_object_widget_dispose_table ((s_widget_dispose_entry *)&g_object_widget_type_table[0].dispose_type)
#else
s_widget_dispose_entry g_object_widget_dispose_table[k_object_widget_type_count] =
{
	{ (void (*)(void))antennas_pool_forget, {0} },
	{ (void (*)(void))cloths_dispose, {0} },
	{ liquids_dispose, {0} }
};
#endif
s_object_type_definition *g_object_type_list;
s_cluster_partition g_light_visibility_clusters;
bool g_object_storage_needs_disposal;
s_loop_allocator *g_object_memory;

// Shuts down the object system by disposing of its widgets and object types before
// releasing their storage. The widgets are antennas, cloth and liquids attached to objects.
// The game state owns the usual pools, so only separately allocated pools would need to be freed here.
// That block never runs, because nothing sets g_object_storage_needs_disposal to true.
// @retail 0xb68c0
void objects_system_shut_down(void)
{
	s_widget_dispose_entry *entry = g_object_widget_dispose_table;
	long count = k_object_widget_type_count;
	do
	{
		if (entry->dispose)
		{
			entry->dispose();
		}
		entry++;
		count--;
	} while (count);

	for (s_object_type_definition *node = g_object_type_list; node; node = node->next)
	{
		if (node->dispose)
		{
			node->dispose();
		}
	}

	// Drop the links from lights to clusters before releasing object storage.
	if (g_light_visibility_clusters.cluster_first_data_references)
	{
		g_light_visibility_clusters.cluster_first_data_references = 0;
	}
	if (g_light_visibility_clusters.cluster_references)
	{
		g_light_visibility_clusters.cluster_references = 0;
	}
	if (g_light_visibility_clusters.data_references)
	{
		g_light_visibility_clusters.data_references = 0;
	}

	if (g_object_storage_needs_disposal)
	{
		s_loop_allocator *memory = g_object_memory;
		c_memory_source *source = memory->source;

		memset(memory, 0, sizeof(*memory));
		source->release(memory);

		data_dispose(g_object_headers);
	}

	// Clear the pointers to the object headers, object memory and the tables for colliding and noncolliding objects.
	// The game state owns the storage.
	g_object_headers = 0;
	g_object_memory = 0;
	if (g_partition_colliding_storage.cluster_first_data_references)
	{
		g_partition_colliding_storage.cluster_first_data_references = 0;
	}
	if (g_partition_colliding_storage.cluster_references)
	{
		g_partition_colliding_storage.cluster_references = 0;
	}
	if (g_partition_colliding_storage.data_references)
	{
		g_partition_colliding_storage.data_references = 0;
	}
	if (g_partition_noncolliding_storage.cluster_first_data_references)
	{
		g_partition_noncolliding_storage.cluster_first_data_references = 0;
	}
	if (g_partition_noncolliding_storage.cluster_references)
	{
		g_partition_noncolliding_storage.cluster_references = 0;
	}
	if (g_partition_noncolliding_storage.data_references)
	{
		g_partition_noncolliding_storage.data_references = 0;
	}
}

// Returns whether the bit for this cluster is set.
static __forceinline bool object_cluster_mask_test(dword const *clusters, long index)
{
	long word_index = index >> (long)k_cluster_word_shift;
	dword mask = 1 << (index & (long)k_cluster_bit_mask);
	dword flags = clusters[word_index];
	bool result = (flags & mask) != 0;
	return result;
}

// Returns true if the object counts as inside the given set of clusters.
// An always-active object passes. A machine can supply its own answer.
// Otherwise the object's own cluster must be in the set.
// @retail 0xb6d60
bool object_is_in_clusters(long object_index, dword const *clusters)
{
	s_object_header_datum *header =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object_common_datum *object = header->object;
	bool result = false;
	if ((bool)((object->object_flags >> _object_always_active_bit) & 1))
		return true;
	if (((1 << header->type) & k_object_machine_flag) &&
		object_dispatch_test_cluster_visibility(object_index, (long)clusters, (long)&result))
		return result;

	// Fall back to the object's own cluster. Keep both reads of the cluster index in the original code.
	if ((volatile short &)header->cluster_index != NONE)
		return object_cluster_mask_test(clusters, (volatile short &)header->cluster_index);
	return result;
}

// Empties the objects, their names and their partitions and resets the object globals for a new map.
// @retail 0xb69d0
void objects_system_begin_map(void)
{
	object_widgets_on_map_load();
	for (s_object_type_definition *node = g_object_type_list; node; node = node->next)
	{
		void (*begin_map)(void) = node->map_begin;
		if (begin_map)
			begin_map();
	}
	lights_reset();

	// Clear the name and cluster lists before the first placement.
	s_record_pool *pool = g_object_headers;
	pool->valid = true;
	record_pool_release_all(pool);
	memset(g_object_indices_by_name, k_empty_index_byte, k_scenario_object_name_count * sizeof(long));
	memset(g_partition_colliding_storage.cluster_first_data_references, k_empty_index_byte,
		k_maximum_clusters * sizeof(long));
	data_make_valid_inlined(g_partition_colliding_storage.cluster_references);
	data_make_valid_inlined(g_partition_colliding_storage.data_references);
	memset(g_partition_noncolliding_storage.cluster_first_data_references, k_empty_index_byte,
		k_maximum_clusters * sizeof(long));
	data_make_valid_inlined(g_partition_noncolliding_storage.cluster_references);
	data_make_valid_inlined(g_partition_noncolliding_storage.data_references);

	// Reset per-map counters and script settings. The game clears unknown0c and unknown10
	// at the start of each map and never reads either field.
	s_object_globals *state = g_object_globals;
	state->updating = 0;
	state->active_garbage_count = 0;
	state->unknown0c = 0;
	state->unknown10 = 0;
	state->last_loud_shot_time = 0;
	state->filters_sound_curves = 0;
	state->holds_final_pose = 0;
	state->first_garbage_index = NONE;
}

// Marks the pool invalid without releasing its storage.
static inline void invalidate_record_pool(void *storage)
{
	s_record_pool *pool = (s_record_pool *)storage;
	if (pool->valid)
		pool->valid = false;
}

// Frees every object and marks the object and light tables as not valid when a map ends.
// @retail 0xb6ab0
void objects_system_end_map(void)
{
	object_widgets_on_map_unload();
	for (s_object_type_definition *node = g_object_type_list; node; node = node->next)
	{
		void (*end_map)(void) = node->map_end;
		if (end_map)
			end_map();
	}

	// Stop light queries before freeing objects from the header pool.
	g_lights->valid = false;
	invalidate_record_pool(g_light_visibility_clusters.cluster_references);
	invalidate_record_pool(g_light_visibility_clusters.data_references);
	s_record_pool *pool = g_object_headers;
	if (pool->valid)
	{
		long index = data_datum_index(pool, record_pool_get_next_used_index(pool, 0));
		while (index != NONE)
		{
			object_free(index);
			long next = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
			index = data_datum_index(pool, record_pool_get_next_used_index(pool, next));
		}
		pool->valid = false;
	}
	invalidate_record_pool(g_partition_colliding_storage.cluster_references);
	invalidate_record_pool(g_partition_colliding_storage.data_references);
	invalidate_record_pool(g_partition_noncolliding_storage.cluster_references);
	invalidate_record_pool(g_partition_noncolliding_storage.data_references);
}

// Returns the next occupied object header and records its slot and object index in the iterator. At the end it
// returns NULL and sets the object index to NONE. The walk is forced inline to match the original's code.
// The pool iterator in data_array.h uses a different search for the next occupied slot.
static __forceinline s_object_header_datum *step_to_next_object_header(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = data_find_index(pool, iterator->index + 1);
	s_object_header_datum *result;
	if (index != NONE)
	{
		result = (s_object_header_datum *)(pool->data + pool->size * index);
		iterator->index = index;
		iterator->datum_index = (result->identifier << (long)k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

// Runs requested post-physics updates except those deferred until the end of the tick. Carriers go first
// so their motion is recorded before their riders update. Pending shots fire after both passes.
// @retail 0xb7060
void objects_update_after_physics()
{
	long *carrier_indices = g_object_carrier_list->object_indices;
	long carrier_count = g_object_carrier_list->object_count;
	g_object_globals->updating = 1;
	for (long i = 0; i < carrier_count; i++)
	{
		long object_index = carrier_indices[i];
		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		if ((header->flags & k_object_header_late_update) && !(header->flags & k_object_header_deferred))
		{
			object_update_after_physics(object_index);
			platform_update_motion(object_index, i);
		}
	}
	s_record_pool_iterator iterator;
	iterator.data = g_object_headers;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_object_header_datum *header;
	while ((header = step_to_next_object_header(&iterator)) != 0)
	{
		if ((header->flags & k_object_header_late_update) && !(header->flags & k_object_header_deferred) &&
			!TEST_FIELD_BIT(header->object->in_carrier_list_word))
			object_update_after_physics(iterator.datum_index);
	}
	weapons_fire_pending_shots();
	g_object_globals->updating = 0;
}

// Runs the object updates before physics, starting with objects that carry others. The main pass visits
// active, awake objects. Objects with deferred updates (new ones, and items and projectiles on a moving
// platform) wait for objects_finish_tick.
// @retail 0xb6f10
void objects_run_tick_updates()
{
	long *carrier_indices = g_object_carrier_list->object_indices;
	long carrier_count = g_object_carrier_list->object_count;
	g_object_globals->updating = 1;
	for (long i = 0; i < carrier_count; i++)
	{
		long object_index = carrier_indices[i];
		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		if ((header->flags & k_object_header_active) && (header->flags & k_object_header_awake) &&
			!(header->flags & k_object_header_deferred))
		{
			object_tick_before_physics(object_index);
			if ((header->flags & k_object_header_late_update) && !(header->flags & k_object_header_deferred))
				platform_mark_carried_objects(object_index);
		}
	}
	s_record_pool_iterator iterator;
	iterator.data = g_object_headers;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_object_header_datum *header;

	// Skip the platforms handled in the carrier pass.
	while ((header = step_to_next_object_header(&iterator)) != 0)
	{
		if ((header->flags & k_object_header_active) && (header->flags & k_object_header_awake) &&
			!(header->flags & k_object_header_deferred))
		{
			s_object_common_datum *object =
				((s_object_header_datum *)g_object_headers->data)[iterator.datum_index & k_object_pool_index_mask].object;
			if (!TEST_FIELD_BIT(object->in_carrier_list_word))
				object_tick_before_physics(iterator.datum_index);
		}
	}
	g_object_globals->updating = 0;
}

// Runs deferred updates for active, awake objects that are not marked for deletion. Pending shots
// fire before marked objects and their remaining children are freed. Garbage collection comes last.
// @retail 0xb7150
void objects_finish_tick()
{
	g_object_globals->updating = 1;
	s_record_pool_iterator iterator;
	iterator.data = g_object_headers;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_object_header_datum *header;
	while ((header = step_to_next_object_header(&iterator)) != 0)
	{
		header->flags &= ~(long)k_object_header_attached_this_tick;
		if ((header->flags & k_object_header_deferred) && (header->flags & k_object_header_active) &&
			(header->flags & k_object_header_awake) &&
			!(header->flags & k_object_header_pending_deletion))
		{
			header->flags &= ~(long)k_object_header_deferred;
			object_tick_before_physics(iterator.datum_index);
			if (header->flags & k_object_header_late_update)
				object_update_after_physics(iterator.datum_index);
		}
	}

	// Finish firing while the objects marked for deletion still exist.
	weapons_fire_pending_shots();
	iterator.data = g_object_headers;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((header = step_to_next_object_header(&iterator)) != 0)
	{
		if (header->flags & k_object_header_pending_deletion)
		{
			object_prepare_for_freeing(iterator.datum_index, true);
			object_free_with_children(iterator.datum_index, true);
		}
	}
	g_object_globals->updating = 0;
	objects_collect_garbage();
}

// Checks each object entered in the map's clusters against the current set of active clusters, even if its
// cluster stayed active.
// An inactive object that passes becomes active if it has a cluster and no parent.
// An active object that fails becomes inactive or gets marked for deletion, except for client copies.
// The previous set and the count are unused callback arguments.
// @retail 0xb6df0
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count)
{
	s_record_pool_iterator iterator;
	iterator.data = g_object_headers;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_object_header_datum *header;
	while ((header = step_to_next_object_header(&iterator)) != 0)
	{
		if (header->flags & k_object_header_in_clusters)
		{
			long object_index = iterator.datum_index;
			bool active = object_is_in_clusters(object_index, current);
			if (header->flags & k_object_header_active)
			{
				if (!active)
				{
					s_object_common_datum *object =
						((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
					if (!simulation_object_is_client_copy(object_index))
					{
						if ((bool)((object->object_flags >> _object_delete_on_deactivation_bit) & 1))
							object_request_deletion(object_index);
						else if (!(bool)((object->object_flags >> _object_always_active_bit) & 1))
						{
							object_make_inactive(object_index);
							physlib_component_mark_islands_cluster_exited(object->physlib_component_index);
						}
					}
				}
			}
			else if (active)
			{
				s_object_common_datum *object =
					((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
				object_make_active(object_index);
				physlib_component_mark_islands_cluster_entered(object->physlib_component_index);
			}
		}
	}
}

// The callbacks of the object system. Nothing uses this table. The game calls the same functions through their
// row in g_game_subsystem_callback_table (game_subsystem_callbacks.cpp).
s_subsystem_callbacks g_object_lifecycle_callback_table =
{
	objects_system_create,
	objects_system_shut_down,
	objects_system_begin_map,
	objects_system_end_map,
	objects_enter_structure_bsp,
	objects_leave_structure_bsp,
	0,
	0,
	objects_update_active_clusters
};

// Reports the noise of a shot by a biped or vehicle to the AI.
// The loud shot timer restarts even when no unit fired the shot.
// @retail 0xbfc30
void unit_report_weapon_noise(long unit_index, long loudness, long priority)
{
	// The pointer matches the original's code.
	long const *priority_reference = &priority;
	if (unit_index != NONE)
	{
		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[unit_index & k_object_pool_index_mask];
		long type_mask = 1;
		if ((type_mask << header->type) & k_object_unit_mask)
			ai_report_weapon_noise(unit_index, *priority_reference, loudness);
	}
	if (loudness == _weapon_noise_loud)
		g_object_globals->last_loud_shot_time = g_game_time_globals->game_time;
}

__declspec(noinline) s_loop_allocator *game_state_loop_allocator_new(long size, char const *name);

// Initializes the object types, widgets and lights and allocates storage for objects and their scenario names.
// Separate cluster partitions for colliding and noncolliding objects let collision queries skip the latter.
// @retail 0xb67c0
void objects_system_create()
{
	object_widgets_initialize();
	object_type_list_link();
	lights_pool_create();
	g_object_headers = data_new("object", k_object_capacity, (long)sizeof(s_object_header_datum), 0, g_game_state_allocator);
	g_object_memory = game_state_loop_allocator_new(k_object_memory_bytes, "objects");
	g_object_storage_needs_disposal = false;
	s_object_globals *state = (s_object_globals *)game_state_reserve_block(NULL, NULL, (long)sizeof(s_object_globals));
	memset(state, 0, (long)sizeof(s_object_globals));
	memset(&g_object_search_marks, 0, sizeof(g_object_search_marks));
	g_object_globals = state;
	g_object_indices_by_name = (long *)game_state_reserve_block(NULL, NULL,
		k_scenario_object_name_count * (long)sizeof(long));

	cluster_partition_initialize(&g_partition_colliding_storage, "collideable object",
		(long)sizeof(s_object_cluster_record));
	cluster_partition_initialize(&g_partition_noncolliding_storage, "noncollideable object",
		(long)sizeof(s_object_cluster_record));
}

s_partition_noncolliding_storage g_partition_noncolliding_storage;

s_partition_colliding_storage g_partition_colliding_storage;
