// @flags /O2 /arch:SSE /Gr
/* The lighting an object is drawn with, kept from frame to frame in a cache of 256 records, and the choice of
   the unit through whose eyes the view is drawn. */

#include "target_cache_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include <string.h>

extern s_record_pool *g_object_lighting_cache_pool;
extern dword g_render_frame_number;

struct s_object_render_header_view
{
	byte unknown00[8];
	byte *object;
};

void object_render_state_update_colors(long object_index, bool force);
struct s_interface_function_context;
void render_context_initialize(s_interface_function_context *context);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);
real __stdcall object_get_function_value_or_zero(long object_index, long name);
struct s_object_list;
extern s_object_list *g_object_globals;
long object_get_root(long object_index);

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
long object_lighting_sample_environment(long object_index, bool value, s_effect_color_query *query);
void object_lighting_build_record(long type, s_effect_color_query const *query, long flag, s_lighting_record *record);
struct s_object;
s_object *object_try_get(long object_index, dword mask);
void object_render_state_update_lighting(long cache_index, long object_index, real priority);

extern s_lighting_record g_object_lighting_uncached_record;

struct s_first_person_model;
struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;
long camera_get_view_type(long player_index);
long __stdcall first_person_weapons_get_models(long user_index, long unit_index, long maximum, s_first_person_model *models);
extern long g_first_person_fallback_unit_index;

long __stdcall object_cached_state_acquire(long object_index);

bool local_player_is_active(long local_player_index);
long camera_scripting_get_first_person_unit(void);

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
            long unit = local_player_is_active(g_render_view_storage.view_context.local_user) ? *(long *)(g_player_records->data + (g_local_player_assignments->entries[g_render_view_storage.view_context.local_user] & 0xffff) * 0x21c + 0x2c) : NONE;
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
    byte *object = ((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    if (object[7] & 1) return (s_lighting_record *)((byte *)g_object_globals + 0x1c);
    short cluster = *(short *)(object + 0xd0);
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
    byte *parent = ((s_object_render_header_view *)g_object_headers->data)[parent_index & 0xffff].object;
    byte *definition = g_tag_instances[*(long *)parent & 0xffff].bytes;
    long special = 0;
    if ((bool)(((*(dword *)(parent + 4)) >> 13) & 1)) special = 1;
    if ((bool)((*(word *)(definition + 2) >> 1) & 1)) special |= 1;
    s_effect_color_query query;
    object_lighting_sample_environment(parent_index, 1, &query);
    object_lighting_build_record(*(short *)definition, &query, special, &g_object_lighting_uncached_record);
    return &g_object_lighting_uncached_record;
}

// Reuses the object's render state or takes a free slot. If the cache is full, it replaces the
// record with the greatest age in frames, counting negative ages as 1000. New states mark lighting
// invalid and copy the current region states for each of the four views.
// @retail 0x3ddd0
long __stdcall object_cached_state_acquire(long object_index)
{
    byte *object = ((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    long cache_index = *(long *)(object + 0xcc);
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
            *(long *)(object + 0xcc) = result;
            object_render_state_update_colors(object_index, true);
        }
    }
    return result;
}
