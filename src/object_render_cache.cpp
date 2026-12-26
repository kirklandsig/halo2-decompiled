// @flags /O2 /Gr
/* What the renderer keeps of each object between frames: its lighting, its packed colors, and the
   permutations and detail level last shown in each player's view. A new map clears the cache. Ending a map
   marks it invalid. */
#include "target_cache_storage.h"
#include "object_datum.h"

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "render_model_tag.h"
#include "object_render_cache.h"
#include <string.h>

#include "render_light_setup.h"
#include "hs_game_evaluators.h"
#include "object_queries.h"
#include "render_queue.h"
#include "color_packing.h"
#include "record_pool.h"
#include "object_default_placement.h"
#include "object_lighting_cache.h"
#include "real_math_types.h"

s_record_pool *g_object_lighting_cache_pool;
double g_render_time;
byte g_sky_render_cache[0x6a8];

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

// Copies the object's current tint colors, packed, to its render state if it has one. Without force this is
// done only for an object whose definition has bit 0 set in runtime_flags. The casts of parameter addresses
// to void here and below match the original's code.
// @retail 0x3dd10
void object_render_state_update_colors(long object_index, bool force)
{
	(void)&object_index;
	(void)&force;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long cache_index = object->lighting_cache_index;
	if (cache_index != NONE && (force || (g_tag_instances[object->definition_index & 0xffff].bytes[offsetof(s_object_definition, runtime_flags)] & 1)))
	{
		s_object_drawing_state *state = &((s_object_drawing_state *)g_object_lighting_cache_pool->data)[cache_index & 0xffff];
		state->inputs.tint_count = 0;
		for (long i = 0; i < k_object_tint_limit; ++i)
		{
			point3f color;
			if (object_get_tint_color(object_index, i, &color))
			{
				state->inputs.tints[i] = pack_color3f((color3f const *)&color);
				++state->inputs.tint_count;
			}
		}
	}
}

long g_render_cache_view_index;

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
			result = OBJECT_RENDER_STATE_AT(cache)->permutations[*(long const *)&g_render_cache_view_index];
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
		signed char *levels = NULL;
		long cache = object_cached_state_acquire(object_index);
		if (cache != NONE)
			levels = OBJECT_RENDER_STATE_AT(cache)->detail_levels;
		levels[g_render_cache_view_index] = value;
	}
}

// Returns the lighting last computed for the object, or for its topmost parent if it has one, or null if
// there is none. Objects lit by a script share one record.
// @retail 0x3dc90
s_lighting_record *__stdcall object_render_state_get_lighting(long object_index)
{
	(void)&object_index;
	s_lighting_record *result = NULL;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (OBJECT_IS_LIT_BY_SCRIPT(object))
		result = SCRIPTED_LIGHTING_GET();
	else if (object->parent_index != NONE)
		result = object_render_state_get_lighting(object_get_root(object_index));
	else
	{
		long cache = object_cached_state_acquire(object_index);
		if (cache != NONE)
		{
			s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(cache);
			if (state->has_lighting)
				result = &state->inputs.lighting;
		}
	}
	return result;
}

// Gives the section to draw for each region of a model at a detail level, NONE for a region with nothing to
// draw. It uses the cached permutations for this view or the first permutation in each region if the
// cache is unavailable or no object was supplied.
// @retail 0x3e420
void render_model_get_shown_sections(long object_index, long tag, signed char *output, byte level)
{
	(void)&level;
	signed char *current = NULL;
	s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[tag & 0xffff].bytes;
	if (object_index != NONE)
		current = object_render_state_get_permutations(object_index);
	for (long i = 0; i < definition->region_count; ++i)
	{
		s_render_model_region_sections *region = &definition->regions[i];
		bool missing_current = current == NULL;
		long index = missing_current ? 0 : current[i];
		if (index != NONE)
		{
			if (index < 0)
				index = 0;
			else if (index > region->permutation_count - 1)
				index = region->permutation_count - 1;
			s_render_model_permutation_sections *permutation = &region->permutations[index];
			output[i] = *(signed char *)&permutation->section_indices[level];  // the low byte
		}
		else
			output[i] = NONE;
	}
}

bool g_object_lighting_blend_enabled = true;

s_lighting_record g_object_lighting_uncached_record;

long g_first_person_fallback_unit_index;

