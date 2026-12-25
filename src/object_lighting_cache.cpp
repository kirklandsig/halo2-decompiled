// @flags /O2 /arch:SSE /Gr
/* The lighting an object is drawn with, kept from frame to frame in a cache of 256 records, and the choice of
   the unit through whose eyes the view is drawn. */

#include "target_cache_storage.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include <string.h>

#include "object_lighting_cache.h"
#include "object_render_cache.h"
#include "fullscreen_passes.h"
#include "object_queries.h"
#include "object_base_type.h"
#include "object_default_placement.h"
#include "object_surface_lighting.h"
#include "camera_lifecycle.h"
#include "camera_modes.h"
#include "first_person_users.h"
#include "local_player_lookup.h"
#include "camera_scripting_view.h"
#include "record_pool.h"

struct s_object_render_header_view
{
	byte unknown00[8];
	byte *object;
};

struct s_object_globals;

struct s_effect_color_query
{
    real unknown00, unknown04, unknown08;
    dword color_a, color_b;
};
struct s_lighting_record
{
    color3f color0;
    vector3f direction0;
    real length, value1c;
    color3f color1;
    vector3f direction1;
    color3f color2;
    vector3f direction2;
    dword unknown50;
};
struct s_object_lighting_cache
{
    short identifier;
    bool valid, initialized;
    long parent;
    dword sample_time, update_time;
    point3f position;
    s_effect_color_query current, target;
    byte unknown44[0x10];
    s_lighting_record lighting;
    byte unknowna8[0x58];
};
void object_render_state_update_lighting(long cache_index, long object_index, real priority);

struct s_first_person_model;

// Finds the unit through whose eyes the view is drawn and collects its first-person models, four at most. A
// unit named by the camera script or by g_first_person_fallback_unit_index goes first, without models.
// @retail 0x3d2c0
void first_person_render_models_update()
{
    g_target_cache_storage.object_index = NONE;
    g_target_cache_storage.model_count = 0;
    g_target_cache_storage.object_index = camera_scripting_get_first_person_unit();
    if (g_target_cache_storage.object_index == NONE)
    {
        g_target_cache_storage.object_index = g_first_person_fallback_unit_index;
        if (g_target_cache_storage.object_index == NONE && g_render_view_storage.view_context.local_user != NONE && !camera_get_view_type(g_render_view_storage.view_context.local_user))
        {
            long unit = local_player_is_active(g_render_view_storage.view_context.local_user) ? PLAYER_DATUM_AT(g_local_player_assignments->entries[g_render_view_storage.view_context.local_user])->unit_index : NONE;
            g_target_cache_storage.object_index = unit;
            g_target_cache_storage.model_count = first_person_weapons_get_models(g_render_view_storage.view_context.local_user, unit, 4, (s_first_person_model *)g_target_cache_storage.models);
        }
    }
}

// Returns the lighting to draw the object with: the scripted lighting, a record stored in the level, or that
// of its topmost parent, which attached objects share. Without a cache record it is worked out on the spot.
// @retail 0x3db00
s_lighting_record *object_lighting_for_drawing(long object_index, real priority)
{
    s_object_common_datum *object = (s_object_common_datum *)((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    if (((byte *)object)[7] & 1) return (s_lighting_record *)((byte *)g_object_globals + 0x1c);
    short cluster = object->lighting_cluster_index;
    if (cluster != NONE)
        return (s_lighting_record *)(*(byte **)((byte *)g_loaded_level_section + 0x230) + cluster * 0x5c + 8);
    long parent_index = object_get_root(object_index);
    long cache_index = object_cached_state_acquire(parent_index);
    if (cache_index != NONE)
    {
        s_object_lighting_cache *cache = (s_object_lighting_cache *)(g_object_lighting_cache_pool->data + (cache_index & 0xffff) * 0x100);
        if (parent_index == object_index) object_render_state_update_lighting(cache_index, object_index, priority);
        else
        {
            long child_cache_index = object_cached_state_acquire(object_index);
            if (child_cache_index != NONE)
            {
                s_object_lighting_cache *child = (s_object_lighting_cache *)(g_object_lighting_cache_pool->data + (child_cache_index & 0xffff) * 0x100);
                child->lighting = cache->lighting;
                child->target = cache->current;
                child->current = cache->current;
            }
        }
        return &cache->lighting;
    }
    s_object_common_datum *parent = (s_object_common_datum *)((s_object_render_header_view *)g_object_headers->data)[parent_index & 0xffff].object;
    s_object_definition *definition = (s_object_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
    long special = 0;
    if ((bool)(((parent->object_flags) >> 13) & 1)) special = 1;
    if ((bool)((definition->flags >> 1) & 1)) special |= 1;
    s_effect_color_query query;
    object_lighting_sample_environment(parent_index, 1, &query);
    object_lighting_build_record(definition->object_type, &query, special, &g_object_lighting_uncached_record);
    return &g_object_lighting_uncached_record;
}

// Reuses the object's render state or takes a free slot. If the cache is full, it replaces the
// record with the greatest age in frames, counting negative ages as 1000. New states mark lighting
// invalid and copy the current region states for each of the four views.
// @retail 0x3ddd0
long __stdcall object_cached_state_acquire(long object_index)
{
    s_object_common_datum *object = (s_object_common_datum *)((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    long cache_index = object->lighting_cache_index;
    long result = NONE;
    bool initialize = false;
    if (cache_index != NONE && *(long *)(g_object_lighting_cache_pool->data + (cache_index & 0xffff) * 0x100 + 4) == object_index)
    {
        result = cache_index;
    }
    if (result == NONE)
    {
        cache_index = record_pool_allocate(g_object_lighting_cache_pool);
        result = cache_index;
        long acquired;
        if (cache_index == NONE)
        {
            real oldest = -3.402823466e+38f;
            long index = data_datum_index(g_object_lighting_cache_pool, record_pool_get_next_used_index(g_object_lighting_cache_pool, 0));
            while (index != NONE)
            {
                long slot = index & 0xffff;
                byte *record = g_object_lighting_cache_pool->data + slot * 0x100;
                real age = (real)((long)g_render_frame_number - *(long *)(record + 0xc));
                if (age < 0.0f) age = 1000.0f;
                if (age > oldest)
                {
                    oldest = age;
                    result = index;
                }
                index = data_datum_index(g_object_lighting_cache_pool, record_pool_get_next_used_index(g_object_lighting_cache_pool, index == NONE ? 0 : slot + 1));
            }
            acquired = result;
        }
        else
            acquired = cache_index;
        if (acquired != NONE)
            initialize = true;
        else
            return result;
    }
    if (result != NONE)
    {
        byte *record = g_object_lighting_cache_pool->data + (result & 0xffff) * 0x100;
        if (initialize)
        {
            *(long *)(record + 4) = object_index;
            *(long *)(record + 8) = NONE;
            *(long *)(record + 0xc) = NONE;
            record[2] = 0;
            record[3] = 0;
            render_context_initialize((s_interface_function_context *)(record + 0x44));
            *(long *)(record + 0x44) = object_index;
            *(long *)(record + 0x48) = (long)object_get_function_value_or_zero;
            *(long *)(record + 0xbc) = NONE;
            long state_count;
            byte *states;
            object_get_region_arrays(object_index, &state_count, &states, NULL, NULL);
            for (long i = 0; i < 4; ++i)
                memcpy(record + 0xc0 + i * 16, states, state_count);
            object->lighting_cache_index = result;
            object_render_state_update_colors(object_index, true);
        }
    }
    return result;
}
