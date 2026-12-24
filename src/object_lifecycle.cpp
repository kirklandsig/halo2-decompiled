// @flags /O2 /Gr
/* The object system as a whole: starting and stopping it, emptying it between maps, the passes over all
   objects in each game tick, and waking or removing objects as the active part of the map changes. */
#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "object_list.h"
#include "effects.h"
#include "object_lifecycle.h"
#include <string.h>

struct s_callback_entry
{
	void (*callback)(void);
	byte unknown04[0x34];
};

struct s_data_header_40
{
	byte unknown00[0x24];
	c_data_allocator *allocator;
	byte unknown28[0x18];
};

void __stdcall antennas_pool_forget(void);
void __stdcall cloths_dispose(void);
void liquids_dispose(void);

/* The shut down callback of each widget type. In the original this is not a table of its own but the
   unknown14 column of g_object_widget_type_table. */
#if GAME_BUILD // The PC version reads that column itself, so that no second copy can differ from it.
struct s_widget_type;
extern s_widget_type g_object_widget_type_table[3];
#define g_object_widget_dispose_table ((s_callback_entry *)((byte *)g_object_widget_type_table + 0x14))
#else
s_callback_entry g_object_widget_dispose_table[3] =
{
	{ (void (*)(void))antennas_pool_forget, {0} },
	{ (void (*)(void))cloths_dispose, {0} },
	{ liquids_dispose, {0} }
};
#endif
s_callback_node *g_object_type_list;
s_cluster_partition g_light_visibility_clusters;
bool g_object_storage_needs_disposal;
s_data_header_40 *g_object_memory;

// Shuts down the widget types and object types, then lets go of the object headers, the object memory and the
// cluster partitions. The headers and memory are freed only when g_object_storage_needs_disposal is set;
// objects_system_create takes them from the game state and clears it.
// @retail 0xb68c0
void objects_system_shut_down(void)
{
	s_callback_entry *entry = g_object_widget_dispose_table;
	long count = 3;
	do
	{
		if (entry->callback)
		{
			entry->callback();
		}
		entry++;
		count--;
	} while (count);

	for (s_callback_node *node = g_object_type_list; node; node = node->next)
	{
		if (node->callback)
		{
			node->callback();
		}
	}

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
		s_data_header_40 *data = g_object_memory;
		c_data_allocator *allocator = data->allocator;

		memset(data, 0, sizeof(*data));
		allocator->deallocate(data);

		data_dispose(g_object_headers);
	}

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

/* An object header. Its flags: 1 active, 2 awake, 4 to be updated again after physics, 8 update put off to
   the end of the tick, 0x10 to be deleted, 0x20 attached to a parent in this tick, 0x40 entered in the
   clusters of the map, 0x80 attached to a parent. */
struct s_object_visibility_header_ab
{
    short salt;
    byte flags;
    byte type;
    volatile short cluster;
    byte unknown06[2];
    byte *object;
};
bool object_dispatch_test_cluster_visibility(long object_index, long a, long b);

static __forceinline bool object_cluster_contains_ab(dword const *clusters, long index)
{
    long word_index = index >> 5;
    dword mask = 1 << (index & 31);
    dword flags = clusters[word_index];
    bool result = (flags & mask) != 0;
    return result;
}

// Tells whether an object is in one of the given clusters. An object marked as always active counts as
// inside, and a machine may decide for itself.
// @retail 0xb6d60
bool object_is_in_clusters(long object_index, dword const *clusters)
{
    s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_object_headers->data)[object_index & 0xffff];
    byte *object = header->object;
    bool result = false;
    if ((bool)((*(dword *)(object + 4) >> 1) & 1))
        return true;
    if (((1 << header->type) & 0x80) && object_dispatch_test_cluster_visibility(object_index, (long)clusters, (long)&result))
        return result;
    if (header->cluster != NONE)
        return object_cluster_contains_ab(clusters, header->cluster);
    return result;
}

void object_widgets_on_map_load(void);
void object_widgets_on_map_unload(void);
void lights_reset(void);
void __stdcall object_free(long object_index);
extern long *g_object_indices_by_name;
extern s_record_pool *g_lights;
struct s_object_list;
extern s_object_list *g_object_globals;

// Empties the objects, their names and their partitions and resets the object globals for a new map.
// @retail 0xb69d0
void objects_system_begin_map(void)
{
    object_widgets_on_map_load();
    for (s_callback_node *node = g_object_type_list; node; node = node->next)
    {
        void (*callback)(void) = *(void (**)(void))((byte *)node + 0x18);
        if (callback) callback();
    }
    lights_reset();
    s_record_pool *pool = g_object_headers;
    pool->valid = true;
    record_pool_release_all(pool);
    memset(g_object_indices_by_name, 0xff, 0x280 * sizeof(long));
    memset(g_partition_colliding_storage.cluster_first_data_references, 0xff, 0x200 * sizeof(long));
    data_make_valid_inlined((s_record_pool *)g_partition_colliding_storage.cluster_references);
    data_make_valid_inlined((s_record_pool *)g_partition_colliding_storage.data_references);
    memset(g_partition_noncolliding_storage.cluster_first_data_references, 0xff, 0x200 * sizeof(long));
    data_make_valid_inlined((s_record_pool *)g_partition_noncolliding_storage.cluster_references);
    data_make_valid_inlined((s_record_pool *)g_partition_noncolliding_storage.data_references);
    byte *state = (byte *)g_object_globals;
    state[3] = 0;
    *(short *)(state + 4) = 0;
    *(long *)(state + 0xc) = 0;
    *(long *)(state + 0x10) = 0;
    *(long *)(state + 0x14) = 0;
    state[0x81] = 0;
    state[0x80] = 0;
    *(long *)(state + 8) = NONE;
}

static inline void pool_invalidate_ab(void *data)
{
    s_record_pool *pool = (s_record_pool *)data;
    if (pool->valid) pool->valid = false;
}

// Frees every object and marks the object and light tables as not valid when a map ends.
// @retail 0xb6ab0
void objects_system_end_map(void)
{
    object_widgets_on_map_unload();
    for (s_callback_node *node = g_object_type_list; node; node = node->next)
    {
        void (*callback)(void) = *(void (**)(void))((byte *)node + 0x1c);
        if (callback) callback();
    }
    g_lights->valid = false;
    pool_invalidate_ab(g_light_visibility_clusters.cluster_references);
    pool_invalidate_ab(g_light_visibility_clusters.data_references);
    s_record_pool *pool = g_object_headers;
    if (pool->valid)
    {
        long index = data_datum_index(pool, record_pool_get_next_used_index(pool, 0));
        while (index != NONE)
        {
            object_free(index);
            long next = index == NONE ? 0 : (index & 0xffff) + 1;
            index = data_datum_index(pool, record_pool_get_next_used_index(pool, next));
        }
        pool->valid = false;
    }
    pool_invalidate_ab(g_partition_colliding_storage.cluster_references);
    pool_invalidate_ab(g_partition_colliding_storage.data_references);
    pool_invalidate_ab(g_partition_noncolliding_storage.cluster_references);
    pool_invalidate_ab(g_partition_noncolliding_storage.data_references);
}

struct s_object_tick_flags_ab
{
    byte unknown00[0xc0];
    word : 3;
    word in_list : 1;
    word : 12;
};

void __stdcall object_update_after_physics(long object_index);
void platform_update_motion(long object_index, long entry_index);
void weapons_fire_pending_shots();

/* Moves an iterator to the next object header in use; returns 0 when there is none left. */
static __forceinline s_object_visibility_header_ab *visibility_header_step(s_record_pool_iterator *iterator)
{
    s_record_pool *data = iterator->data;
    long index = data_find_index(data, iterator->index + 1);
    s_object_visibility_header_ab *result;
    if (index != NONE)
    {
        result = (s_object_visibility_header_ab *)(data->data + data->size * index);
        iterator->index = index;
        iterator->datum_index = (result->salt << 16) | index;
    }
    else
    {
        iterator->index = data->maximum_count;
        iterator->datum_index = NONE;
        result = 0;
    }
    return result;
}

// Runs requested post-physics updates except those deferred by header flag 8. Carriers go first
// so their motion is recorded before their riders update. Pending shots fire after both passes.
// @retail 0xb7060
void objects_update_after_physics()
{
    long *indices = g_object_carrier_list->object_indices;
    long count = g_object_carrier_list->object_count;
    ((byte *)g_object_globals)[3] = 1;
    for (long i = 0; i < count; i++)
    {
        long object_index = indices[i];
        s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_object_headers->data)[object_index & 0xffff];
        if ((header->flags & 4) && !(header->flags & 8))
        {
            object_update_after_physics(object_index);
            platform_update_motion(object_index, i);
        }
    }
    s_record_pool_iterator iterator;
    iterator.data = g_object_headers;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    s_object_visibility_header_ab *header;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        if ((header->flags & 4) && !(header->flags & 8) &&
            !TEST_FIELD_BIT(((s_object_tick_flags_ab *)header->object)->in_list))
            object_update_after_physics(iterator.datum_index);
    }
    weapons_fire_pending_shots();
    ((byte *)g_object_globals)[3] = 0;
}

bool __stdcall object_tick_before_physics(long object_index);
void platform_mark_carried_objects(long object_index);
void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);
void objects_collect_garbage();

// Updates every active and awake object in a tick, those that carry others first. Objects with header flag 8
// (new ones, and items and projectiles on a moving platform) wait for objects_finish_tick.
// @retail 0xb6f10
void objects_run_tick_updates()
{
    long *indices = g_object_carrier_list->object_indices;
    long count = g_object_carrier_list->object_count;
    ((byte *)g_object_globals)[3] = 1;
    for (long i = 0; i < count; i++)
    {
        long object_index = indices[i];
        s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_object_headers->data)[object_index & 0xffff];
        if ((header->flags & 1) && (header->flags & 2) && !(header->flags & 8))
        {
            object_tick_before_physics(object_index);
            if ((header->flags & 4) && !(header->flags & 8))
                platform_mark_carried_objects(object_index);
        }
    }
    s_record_pool_iterator iterator;
    iterator.data = g_object_headers;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    s_object_visibility_header_ab *header;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        if ((header->flags & 1) && (header->flags & 2) && !(header->flags & 8))
        {
            s_object_tick_flags_ab *object = (s_object_tick_flags_ab *)((s_object_visibility_header_ab *)g_object_headers->data)[iterator.datum_index & 0xffff].object;
            if (!TEST_FIELD_BIT(object->in_list))
                object_tick_before_physics(iterator.datum_index);
        }
    }
    ((byte *)g_object_globals)[3] = 0;
}

// Runs deferred updates for active, awake objects that are not marked for deletion. Pending shots
// fire before marked objects and their children are freed. Garbage collection comes last.
// @retail 0xb7150
void objects_finish_tick()
{
    ((byte *)g_object_globals)[3] = 1;
    s_record_pool_iterator iterator;
    iterator.data = g_object_headers;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    s_object_visibility_header_ab *header;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        header->flags &= ~0x20;
        if ((header->flags & 8) && (header->flags & 1) && (header->flags & 2) && !(header->flags & 0x10))
        {
            header->flags &= ~8;
            object_tick_before_physics(iterator.datum_index);
            if (header->flags & 4)
                object_update_after_physics(iterator.datum_index);
        }
    }
    weapons_fire_pending_shots();
    iterator.data = g_object_headers;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        if (header->flags & 0x10)
        {
            object_prepare_for_freeing(iterator.datum_index, true);
            object_free_with_children(iterator.datum_index, true);
        }
    }
    ((byte *)g_object_globals)[3] = 0;
    objects_collect_garbage();
}

void object_make_active(long object_index);
void object_make_inactive(long object_index);
void __stdcall object_request_deletion(long object_index);
bool simulation_object_is_client_copy(long object_index);
void havok_component_contacts_mark1(long component_index);
void havok_component_contacts_mark2(long component_index);

// Activates registered objects in active clusters, including client copies. Outside those clusters,
// active objects are deactivated or marked for deletion unless they are client copies.
// @retail 0xb6df0
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count)
{
    s_record_pool_iterator iterator;
    iterator.data = g_object_headers;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    s_object_visibility_header_ab *header;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        if (header->flags & 0x40)
        {
            long object_index = iterator.datum_index;
            bool active = object_is_in_clusters(object_index, current);
            if (header->flags & 1)
            {
                if (!active)
                {
                    byte *object = ((s_object_visibility_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
                    if (!simulation_object_is_client_copy(object_index))
                    {
                        if ((bool)((*(dword *)(object + 4) >> 17) & 1))
                            object_request_deletion(object_index);
                        else if (!(bool)((*(dword *)(object + 4) >> 1) & 1))
                        {
                            object_make_inactive(object_index);
                            havok_component_contacts_mark2(*(long *)(object + 0xb4));
                        }
                    }
                }
            }
            else if (active)
            {
                byte *object = ((s_object_visibility_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
                object_make_active(object_index);
                havok_component_contacts_mark1(*(long *)(object + 0xb4));
            }
        }
    }
}

void objects_system_create();
void objects_enter_structure_bsp();
void objects_leave_structure_bsp();

struct s_object_lifecycle_ab
{
    void (*events[8])();
    void (__stdcall *clusters_changed)(dword const *previous, dword const *current, long count);
};

// The object system's entry points as the game calls them for each event; two events are not used.
s_object_lifecycle_ab g_object_lifecycle_callback_table =
{
    { objects_system_create, objects_system_shut_down, objects_system_begin_map, objects_system_end_map,
      objects_enter_structure_bsp, objects_leave_structure_bsp, 0, 0 },
    objects_update_active_clusters
};

bool object_or_parent_hidden(long object_index);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags);
void object_refresh_cluster_record(long object_index);
void object_release_scenario_name(long object_index);
void __stdcall scenery_unregister(long object_index);
void game_engine_release_map_item(long object_index, long index);
void __stdcall object_list_erase(long object_index);
void object_list_update(long object_index, bool add, long delta);
void simulation_object_release_entity(long object_index);
void object_interpolated_values_clear_all(long object_index);

void ai_report_weapon_noise(long unit_index, long priority, long value);

// Lets the actors know of a shot by a biped or vehicle. The value is the loudness from the barrel's
// definition; 2 is loud, and the time of such a shot is noted even when no unit fired it.
// @retail 0xbfc30
void unit_report_weapon_noise(long unit_index, long value, long priority)
{
    // The pointer matches the original's code.
    long const *priority_reference = &priority;
    if (unit_index != NONE)
    {
        struct s_header { word identifier; byte flags; byte type; dword unknown04; byte *object; };
        s_header *header = &((s_header *)g_object_headers->data)[unit_index & 0xffff];
        long type_mask = 1;
        if ((type_mask << header->type) & 3)
            ai_report_weapon_noise(unit_index, *priority_reference, value);
    }
    if (value == 2)
        *(long *)((byte *)g_object_globals + 0x14) = g_game_time_globals->game_time;
}

struct s_remove_object_header
{
    word identifier;
    byte flags;
    byte type;
    dword unknown04;
    byte *object;
};

void object_widgets_initialize();
void object_type_list_link();
void lights_pool_create();
struct s_loop_allocator;
__declspec(noinline) s_loop_allocator *game_state_loop_allocator_new(long size, char const *name);
void *game_state_reserve_block(char const *name, char const *type, long size);
void cluster_partition_initialize(s_cluster_partition *partition, char const *name, long payload_size);

s_record_pool *data_new(char const *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator);

// Creates room for 2048 objects with 1 MB of memory for their data, the object globals, 640 scenario object
// names, and the two cluster partitions, one for objects that collide and one for those that do not.
// @retail 0xb67c0
void objects_system_create()
{
    object_widgets_initialize();
    object_type_list_link();
    lights_pool_create();
    g_object_headers = data_new("object", 0x800, 12, 0, g_game_state_allocator);
    g_object_memory = (s_data_header_40 *)game_state_loop_allocator_new(0x100000, "objects");
    g_object_storage_needs_disposal = false;
    byte *state = (byte *)game_state_reserve_block(NULL, NULL, 0x84);
    memset(state, 0, 0x84);
    memset(&g_object_masks_storage, 0, sizeof(g_object_masks_storage));
    g_object_globals = (s_object_list *)state;
    g_object_indices_by_name = (long *)game_state_reserve_block(NULL, NULL, 0xa00);
    cluster_partition_initialize(&g_partition_colliding_storage, "collideable object", 0x14);
    cluster_partition_initialize(&g_partition_noncolliding_storage, "noncollideable object", 0x14);
}

s_partition_noncolliding_storage g_partition_noncolliding_storage;

s_partition_colliding_storage g_partition_colliding_storage;
