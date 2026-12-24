// @flags /O2 /Gr /arch:SSE
// Keeps the cached lighting of an object up to date: when it is sampled, and how it blends to a new sample.
#include "base_definitions.h"
#include "globals.h"
#include "object_lighting_update.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"

extern s_record_pool *g_object_lighting_cache_pool;
extern dword g_render_frame_number;
extern bool g_object_lighting_blend_enabled;
long object_lighting_sample_environment(long object_index, bool value, s_effect_color_query *query);
void object_lighting_build_record(long type, s_effect_color_query const *query, long flag, s_lighting_record *record);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
real magnitude3d(vector3f const *vector);
real distance3d(point3f const *first, point3f const *second);
struct s_object;
s_object *object_try_get(long object_index, dword mask);
void vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step);
void packed_color_approach(dword *current, dword const *target, real step);

/* Refreshes one object's cached lighting. A new sample is taken every 4 to 61 frames, more often at a higher
   priority, and only when the object has moved at least 0.05 units since the last one. The current light then
   moves toward the sample, faster for a faster object and not at all below a speed of 0.15, or is replaced by
   it when the record is new or the object was not drawn in the last frame. A finished record is left alone
   while the object's physics is at rest.
   The sample flag is set in both arms of the rebuild test to match the original's code. */
// @retail 0x3dfe0
void object_render_state_update_lighting(long cache_index, long object_index, real priority)
{
    s_object_lighting_cache *cache = (s_object_lighting_cache *)(g_object_lighting_cache_pool->data + (cache_index & 0xffff) * 0x100);
    long elapsed = g_render_frame_number - cache->sample_time;
    if (!elapsed) return;
    bool update = false;
    long update_elapsed = g_render_frame_number - cache->update_time;
    byte *object = ((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    bool force = !cache->initialized || !cache->valid;
    if (elapsed < 0) elapsed = 1;
    bool sample;
    if (force)
    {
        sample = true;
        update = true;
    }
    else if (object[0xc1] & 1) return;
    else sample = true;
    if (cache->sample_time != (dword)NONE)
    {
        if (priority > 400.0f) sample = elapsed > 3;
        else if (priority > 200.0f) sample = elapsed > 6;
        else if (priority > 100.0f) sample = elapsed > 9;
        else if (priority > 50.0f) sample = elapsed > 15;
        else if (priority > 10.0f) sample = elapsed > 45;
        else sample = elapsed > 60;
    }
    if (cache->update_time == (dword)NONE || update_elapsed > 1) update = true;
    if (sample)
    {
        bool stationary = false;
        if (cache->valid)
        {
            vector3f delta;
            vector3d_from_points3d(&cache->position, (point3f *)(object + 0x30), &delta);
            stationary = dot3f(&delta, &delta) < 0.002500000176951289f;
        }
        if (!stationary)
        {
            cache->sample_time = g_render_frame_number;
            if ((byte)object_lighting_sample_environment(object_index, force, &cache->target))
            {
                cache->valid = true;
                cache->position = *(point3f *)(object + 0x30);
            }
        }
    }
    if (!cache->valid) return;
    if (cache->initialized && g_object_lighting_blend_enabled && !update)
    {
        s_effect_color_query *current = &cache->current;
        s_effect_color_query const *target = &cache->target;
        vector3f velocity;
        object_root_read_velocities(object_index, &velocity, 0);
        real blend = (magnitude3d(&velocity) - 0.15000000596046448f) * 0.03350083902478218f;
        if (blend < 0.0f) blend = 0.0f;
        else if (blend > 1.0f) blend = 1.0f;
        if (blend > 0.0f ||
            (distance3d(&cache->position, (point3f *)(object + 0x30)) > 0.05000000074505806f && blend > 0.0f) ||
            object_try_get(object_index, 0x80))
        {
            real half = blend * 0.5f;
            vector3d_approach_direction_and_length((vector3f *)current, (vector3f const *)target, blend * 0.009999999776482582f);
            packed_color_approach(&current->color_b, &target->color_b, half);
            packed_color_approach(&current->color_a, &target->color_a, half);
        }
    }
    else
        cache->current = cache->target;
    long special = 0;
    long type = NONE;
    if (cache->parent != NONE)
    {
        byte *parent = ((s_object_render_header_view *)g_object_headers->data)[cache->parent & 0xffff].object;
        s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)parent & 0xffff].bytes;
        type = definition->object_type;
        if ((bool)(((*(dword *)(parent + 4)) >> 13) & 1)) special = 1;
        if ((bool)((definition->flags >> 1) & 1)) special |= 1;
    }
    object_lighting_build_record(type, &cache->current, special, &cache->lighting);
    cache->initialized = true;
}
