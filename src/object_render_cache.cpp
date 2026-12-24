// @flags /O2 /Gr
/* What the renderer keeps of each object between frames: its lighting, its packed colors, and the
   permutations and detail level last shown in each player's view. A new map clears the cache. Ending a map
   marks it invalid. */
#include "target_cache_storage.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "object_lighting_update.h"
#include "object_render_cache.h"
#include <string.h>

s_record_pool *g_object_lighting_cache_pool;
double g_render_time;
byte g_sky_render_cache[0x6a8];
extern long g_object_shadow_marker_count;
extern long g_object_camera[12];
extern byte g_object_camera_replaces_view;

bool object_or_parent_hidden(long object_index);

// Tells whether neither the object nor a parent is hidden. out, which may be null, gets whether it is the
// object seen in first person, false for a hidden one.
// @retail 0x3d7c0
bool object_can_be_rendered(long object_index, bool *out)
{
	bool result = false;
	/* Written this way to match the original's code. */
	volatile bool fallback = false;
	bool current;
	if (!object_or_parent_hidden(object_index))
	{
		result = true;
		current = object_index == g_target_cache_storage.object_index;
	}
	else
		current = fallback;
	if (out)
		*out = current;
	return result;
}

void render_queues_dispose(void);

// Frees the draw lists and lets go of the cached object render states.
// @retail 0x2b5c0
void render_globals_teardown(void)
{
	render_queues_dispose();
	g_object_lighting_cache_pool = 0;
}

// Resets the object render states, shadow marker count, object camera and sky cache for a new map.
// @retail 0x2b540
void render_reset_for_map(void)
{
	g_render_time = 0.0;
	*(volatile long *)&g_object_shadow_marker_count = 0;
	g_object_lighting_cache_pool->valid = true;
	record_pool_release_all(g_object_lighting_cache_pool);
	memset(g_object_camera, 0, sizeof(g_object_camera));
	memset(g_sky_render_cache, 0, sizeof(g_sky_render_cache));
	g_object_camera[0] = NONE;
	g_object_camera_replaces_view = false;
}

// Marks the cached object render states as unusable when the map ends.
// @retail 0x2b5a0
void render_close_map_states(void)
{
	if (g_object_lighting_cache_pool)
	{
		if (g_object_lighting_cache_pool->valid)
		{
			g_object_lighting_cache_pool->valid = false;
		}
	}
}

bool object_get_tint_color(long object_index, long index, point3f *out);
dword __cdecl pack_color3f(color3f const *color);

struct s_object_render_state_colors_view
{
	byte unknown00[0xa8];
	dword colors[4];
	byte count;
	byte unknownb9[0x47];
};

// Copies the object's current tint colors, packed, to its render state if it has one. Without force this is
// done only for an object whose definition has bit 0 set in runtime_flags at 0x1c. The casts of parameter
// addresses to void here and below match the original's code.
// @retail 0x3dd10
void object_render_state_update_colors(long object_index, bool force)
{
	(void)&object_index;
	(void)&force;
	byte *object = ((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	long cache_index = *(long *)(object + 0xcc);
	if (cache_index != NONE && (force || (g_tag_instances[*(long *)object & 0xffff].bytes[0x1c] & 1)))
	{
		s_object_render_state_colors_view *cache = &((s_object_render_state_colors_view *)g_object_lighting_cache_pool->data)[cache_index & 0xffff];
		cache->count = 0;
		for (long i = 0; i < 4; ++i)
		{
			point3f color;
			if (object_get_tint_color(object_index, i, &color))
			{
				cache->colors[i] = pack_color3f((color3f const *)&color);
				++cache->count;
			}
		}
	}
}

extern dword g_render_frame_number;
long g_render_cache_view_index;
struct s_interface_function_context;
void render_context_initialize(s_interface_function_context *context);
real __stdcall object_get_function_value_or_zero(long object_index, long name);
struct s_object_list;
extern s_object_list *g_object_globals;
long object_get_root(long object_index);
long __stdcall object_cached_state_acquire(long object_index);

// Returns the current player's cached permutations, or null without a player view or cache record.
// A new record starts with the object's current permutations in all four views.
// @retail 0x3d430
signed char *object_render_state_get_permutations(long object_index)
{
    signed char *result = NULL;
    if (current_view_is_player())
    {
        long cache = object_cached_state_acquire(object_index);
        if (cache != NONE)
        {
            // The view index is read through a cast to match the original's code.
            result = (signed char *)(g_object_lighting_cache_pool->data + (cache & 0xffff) * 0x100 + 0xc0 + *(long const *)&g_render_cache_view_index * 16);
        }
    }
    return result;
}

// Stores the detail level at which the current player's view last showed the object.
__declspec(noinline)
// @retail 0x4c640
void object_render_state_set_detail_level(long object_index, signed char value)
{
    (void)&object_index;
    (void)&value;
    if (current_view_is_player())
    {
        byte *slot = NULL;
        long cache = object_cached_state_acquire(object_index);
        if (cache != NONE)
            slot = g_object_lighting_cache_pool->data + (cache & 0xffff) * 0x100 + 0xbc;
        slot[g_render_cache_view_index] = (byte)value;
    }
}

// Returns the lighting last computed for the object, or for its topmost parent if it has one, or null if
// there is none. Objects with bit 24 of their flags set share one record in g_object_globals.
// @retail 0x3dc90
byte *__stdcall object_render_state_get_lighting(long object_index)
{
    (void)&object_index;
    byte *result = NULL;
    byte *object = ((s_object_render_header_view *)g_object_headers->data)[object_index & 0xffff].object;
    if (object[7] & 1)
        result = (byte *)g_object_globals + 0x1c;
    else if (*(long *)(object + 0x14) != NONE)
        result = object_render_state_get_lighting(object_get_root(object_index));
    else
    {
        long cache = object_cached_state_acquire(object_index);
        if (cache != NONE)
        {
            byte *record = g_object_lighting_cache_pool->data + (cache & 0xffff) * 0x100;
            if (record[3]) result = record + 0x54;
        }
    }
    return result;
}

// Gives the section to draw for each region of a model at a detail level, 0xff for a region with nothing to
// draw. It uses the cached permutations for this view or the first permutation in each region if the
// cache is unavailable or no object was supplied.
// @retail 0x3e420
void render_model_get_shown_sections(long object_index, long tag, signed char *output, byte level)
{
    (void)&level;
    signed char *current = NULL;
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    if (object_index != NONE) current = object_render_state_get_permutations(object_index);
    for (long i = 0; i < *(long *)(definition + 0x1c); ++i)
    {
        byte *group = *(byte **)(definition + 0x20) + i * 16;
        bool missing_current = current == NULL;
        long index = missing_current ? 0 : current[i];
        if (index != NONE)
        {
            if (index < 0) index = 0;
            else if (index > *(long *)(group + 8) - 1) index = *(long *)(group + 8) - 1;
            byte *variant = *(byte **)(group + 0xc) + index * 16;
            output[i] = variant[4 + level * 2];
        }
        else output[i] = (signed char)0xff;
    }
}

bool g_object_lighting_blend_enabled = true;
long object_lighting_sample_environment(long object_index, bool value, s_effect_color_query *query);
void object_lighting_build_record(long type, s_effect_color_query const *query, long flag, s_lighting_record *record);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
real magnitude3d(vector3f const *vector);
real distance3d(point3f const *first, point3f const *second);
struct s_object;
s_object *object_try_get(long object_index, dword mask);
void vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step);
void packed_color_approach(dword *current, dword const *target, real step);

void object_render_state_update_lighting(long cache_index, long object_index, real priority);

s_lighting_record g_object_lighting_uncached_record;

struct s_first_person_model;
struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;
long camera_get_view_type(long player_index);
long __stdcall first_person_weapons_get_models(long user_index, long unit_index, long maximum, s_first_person_model *models);
long g_first_person_fallback_unit_index;

