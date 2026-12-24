// @flags /O2 /Gr
#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
/* OBJECT_LIFECYCLE.CPP: objects_system_shut_down (entry 27, dispose) */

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

/* in retail, g_4674ac is the unknown14 column of g_467498 (0x467498 + 0x14, stride 0x38) */
#if GAME_BUILD // the column of the table itself (object_widgets.cpp), so that no second copy can differ from it
struct s_widget_type;
extern s_widget_type g_467498[3];
#define g_4674ac ((s_callback_entry *)((byte *)g_467498 + 0x14))
#else
s_callback_entry g_4674ac[3] =
{
	{ (void (*)(void))antennas_pool_forget, {0} },
	{ (void (*)(void))cloths_dispose, {0} },
	{ liquids_dispose, {0} }
};
#endif
s_callback_node *g_4e0330;
s_cluster_partition g_4e0310_partition;
bool g_4de2f0;
s_data_header_40 *g_4de2ec;

// Disposes of the object types, the object headers and memory and the object partitions.
// @retail 0xb68c0
void objects_system_shut_down(void)
{
	s_callback_entry *entry = g_4674ac;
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

	for (s_callback_node *node = g_4e0330; node; node = node->next)
	{
		if (node->callback)
		{
			node->callback();
		}
	}

	if (g_4e0310_partition.cluster_first_data_references)
	{
		g_4e0310_partition.cluster_first_data_references = 0;
	}
	if (g_4e0310_partition.cluster_references)
	{
		g_4e0310_partition.cluster_references = 0;
	}
	if (g_4e0310_partition.data_references)
	{
		g_4e0310_partition.data_references = 0;
	}

	if (g_4de2f0)
	{
		s_data_header_40 *data = g_4de2ec;
		c_data_allocator *allocator = data->allocator;

		memset(data, 0, sizeof(*data));
		allocator->deallocate(data);

		data_dispose(g_4e0300);
	}

	g_4e0300 = 0;
	g_4de2ec = 0;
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

// Tells whether an object is in one of the given clusters or is always active.
// @retail 0xb6d60
bool object_is_in_clusters(long object_index, dword const *clusters)
{
    s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_4e0300->data)[object_index & 0xffff];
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
extern long *g_4de2d0;
extern s_record_pool *g_4e030c;
struct s_object_list;
extern s_object_list *g_4de2f4;

// Empties the objects, their names and their partitions and resets the object globals for a new map.
// @retail 0xb69d0
void objects_system_begin_map(void)
{
    object_widgets_on_map_load();
    for (s_callback_node *node = g_4e0330; node; node = node->next)
    {
        void (*callback)(void) = *(void (**)(void))((byte *)node + 0x18);
        if (callback) callback();
    }
    lights_reset();
    s_record_pool *pool = g_4e0300;
    pool->valid = true;
    record_pool_release_all(pool);
    memset(g_4de2d0, 0xff, 0x280 * sizeof(long));
    memset(g_partition_colliding_storage.cluster_first_data_references, 0xff, 0x200 * sizeof(long));
    data_make_valid_inlined((s_record_pool *)g_partition_colliding_storage.cluster_references);
    data_make_valid_inlined((s_record_pool *)g_partition_colliding_storage.data_references);
    memset(g_partition_noncolliding_storage.cluster_first_data_references, 0xff, 0x200 * sizeof(long));
    data_make_valid_inlined((s_record_pool *)g_partition_noncolliding_storage.cluster_references);
    data_make_valid_inlined((s_record_pool *)g_partition_noncolliding_storage.data_references);
    byte *state = (byte *)g_4de2f4;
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

// Frees every object and closes the object and light tables when a map ends.
// @retail 0xb6ab0
void objects_system_end_map(void)
{
    object_widgets_on_map_unload();
    for (s_callback_node *node = g_4e0330; node; node = node->next)
    {
        void (*callback)(void) = *(void (**)(void))((byte *)node + 0x1c);
        if (callback) callback();
    }
    g_4e030c->valid = false;
    pool_invalidate_ab(g_4e0310_partition.cluster_references);
    pool_invalidate_ab(g_4e0310_partition.data_references);
    s_record_pool *pool = g_4e0300;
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

/* the data iterator's step over the object headers (g_4e0300) as retail
   inlines it in this file: the next-used-index scan in its do/while form */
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

// Runs the update after the physics step on every object woken this tick, then fires the waiting shots.
// @retail 0xb7060
void objects_update_after_physics()
{
    long *indices = g_5107f0->object_indices;
    long count = g_5107f0->object_count;
    ((byte *)g_4de2f4)[3] = 1;
    for (long i = 0; i < count; i++)
    {
        long object_index = indices[i];
        s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_4e0300->data)[object_index & 0xffff];
        if ((header->flags & 4) && !(header->flags & 8))
        {
            object_update_after_physics(object_index);
            platform_update_motion(object_index, i);
        }
    }
    s_record_pool_iterator iterator;
    iterator.data = g_4e0300;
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
    ((byte *)g_4de2f4)[3] = 0;
}

bool __stdcall object_tick_before_physics(long object_index);
void platform_mark_carried_objects(long object_index);
void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);
void objects_collect_garbage();

// Updates every active and awake object in a tick, those that carry others first.
// @retail 0xb6f10
void objects_run_tick_updates()
{
    long *indices = g_5107f0->object_indices;
    long count = g_5107f0->object_count;
    ((byte *)g_4de2f4)[3] = 1;
    for (long i = 0; i < count; i++)
    {
        long object_index = indices[i];
        s_object_visibility_header_ab *header = &((s_object_visibility_header_ab *)g_4e0300->data)[object_index & 0xffff];
        if ((header->flags & 1) && (header->flags & 2) && !(header->flags & 8))
        {
            object_tick_before_physics(object_index);
            if ((header->flags & 4) && !(header->flags & 8))
                platform_mark_carried_objects(object_index);
        }
    }
    s_record_pool_iterator iterator;
    iterator.data = g_4e0300;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    s_object_visibility_header_ab *header;
    while ((header = visibility_header_step(&iterator)) != 0)
    {
        if ((header->flags & 1) && (header->flags & 2) && !(header->flags & 8))
        {
            s_object_tick_flags_ab *object = (s_object_tick_flags_ab *)((s_object_visibility_header_ab *)g_4e0300->data)[iterator.datum_index & 0xffff].object;
            if (!TEST_FIELD_BIT(object->in_list))
                object_tick_before_physics(iterator.datum_index);
        }
    }
    ((byte *)g_4de2f4)[3] = 0;
}

// Runs the updates put off during the tick, frees the objects marked for deletion and collects garbage.
// @retail 0xb7150
void objects_finish_tick()
{
    ((byte *)g_4de2f4)[3] = 1;
    s_record_pool_iterator iterator;
    iterator.data = g_4e0300;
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
    iterator.data = g_4e0300;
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
    ((byte *)g_4de2f4)[3] = 0;
    objects_collect_garbage();
}

void object_make_active(long object_index);
void object_make_inactive(long object_index);
void __stdcall object_request_deletion(long object_index);
bool simulation_object_is_client_copy(long object_index);
void havok_component_contacts_mark1(long component_index);
void havok_component_contacts_mark2(long component_index);

// Activates the objects in the active clusters and deactivates or deletes those outside them.
// @retail 0xb6df0
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count)
{
    s_record_pool_iterator iterator;
    iterator.data = g_4e0300;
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
                    byte *object = ((s_object_visibility_header_ab *)g_4e0300->data)[object_index & 0xffff].object;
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
                byte *object = ((s_object_visibility_header_ab *)g_4e0300->data)[object_index & 0xffff].object;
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

// The object's nine lifecycle slots, including the two unused slots.
s_object_lifecycle_ab g_4411a4 =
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

// Lets the actors know of a shot by a unit, and notes the time of a loud one.
// @retail 0xbfc30
void unit_report_weapon_noise(long unit_index, long value, long priority)
{
    long const *priority_reference = &priority;
    if (unit_index != NONE)
    {
        struct s_header { word identifier; byte flags; byte type; dword unknown04; byte *object; };
        s_header *header = &((s_header *)g_4e0300->data)[unit_index & 0xffff];
        long type_mask = 1;
        if ((type_mask << header->type) & 3)
            ai_report_weapon_noise(unit_index, *priority_reference, value);
    }
    if (value == 2)
        *(long *)((byte *)g_4de2f4 + 0x14) = g_510c54->game_time;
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

// Creates the object headers and memory, the object globals and names and the two object partitions.
// @retail 0xb67c0
void objects_system_create()
{
    object_widgets_initialize();
    object_type_list_link();
    lights_pool_create();
    g_4e0300 = data_new("object", 0x800, 12, 0, g_510c2c);
    g_4de2ec = (s_data_header_40 *)game_state_loop_allocator_new(0x100000, "objects");
    g_4de2f0 = false;
    byte *state = (byte *)game_state_reserve_block(NULL, NULL, 0x84);
    memset(state, 0, 0x84);
    memset(&g_object_masks_storage, 0, sizeof(g_object_masks_storage));
    g_4de2f4 = (s_object_list *)state;
    g_4de2d0 = (long *)game_state_reserve_block(NULL, NULL, 0xa00);
    cluster_partition_initialize(&g_partition_colliding_storage, "collideable object", 0x14);
    cluster_partition_initialize(&g_partition_noncolliding_storage, "noncollideable object", 0x14);
}




s_partition_noncolliding_storage g_partition_noncolliding_storage;

s_partition_colliding_storage g_partition_colliding_storage;
