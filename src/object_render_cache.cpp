// @flags /O2 /Gr
/* Keeps each object's lighting and packed colors between frames. Each player's view also remembers the
   last detail level and the permutation of each model region, the choice of how that region looks.
   object_can_be_rendered checks visibility and render_model_get_shown_sections maps the choices
   to the pieces of geometry to draw. A new map clears the cache. Ending a map marks it invalid.
   The cache is g_object_lighting_cache_pool. Its slots are s_object_drawing_state records, which the function
   names call render states. object_cached_state_acquire in object_lighting_cache.cpp hands them out. */
#include "first_person_render_models.h"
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
#include "object_placement_flags.h"
#include "object_lighting_cache.h"
#include "real_math_types.h"
#include "port_differences.h"

s_record_pool *g_object_lighting_cache_pool;
double g_render_time;
// Keeps the sky model's node matrices from sky_model_build_nodes to sky_model_render. They start at byte 0x20
// (s_node_matrix_cache in render_lights_shadows_sky.cpp).
byte g_sky_render_cache[k_sky_model_cache_bytes];

// Tells whether the object can be drawn. A hidden object or one pending deletion also hides its descendants.
// The optional output is true only for the visible unit whose first-person view is being drawn.
// @retail 0x3d7c0
bool object_can_be_rendered(long object_index, bool *is_first_person_unit)
{
	bool result = false;
	/* Written this way to match the original's code. */
	volatile bool fallback = false;
	bool drawn_in_first_person;
	if (!object_or_parent_hidden(object_index))
	{
		result = true;
		drawn_in_first_person = object_index == g_first_person_render_models.object_index;
	}
	else
		drawn_in_first_person = fallback;
	if (is_first_person_unit)
		*is_first_person_unit = drawn_in_first_person;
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
	// The volatile write matches the original's code.
	*(volatile long *)&g_object_shadow_marker_count = 0;
	g_object_lighting_cache_pool->valid = true;
	record_pool_release_all(g_object_lighting_cache_pool);
	memset(g_object_camera, 0, sizeof(g_object_camera));
	memset(g_sky_render_cache, 0, sizeof(g_sky_render_cache));
	g_object_camera[k_object_camera_index_slot] = NONE;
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

// Packs the object's current tints into its cache slot without checking ownership. A forced update bypasses the
// definition's flag for change colors. The casts of parameter addresses to void here and below match the
// original's code.
// @retail 0x3dd10
void object_render_state_update_colors(long object_index, bool force)
{
	(void)&object_index;
	(void)&force;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long cache_index = object->lighting_cache_index;
	if (cache_index != NONE && (force ||
		(((s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->runtime_flags_low &
			k_object_shows_change_colors_flag)))
	{
		s_object_drawing_state *state = &((s_object_drawing_state *)g_object_lighting_cache_pool->data)[
			cache_index & k_record_pool_index_mask];
		// As in the original, an evicted object's index can now select another object's tints.
		state->inputs.tint_count = 0;
		for (long i = 0; i < k_object_tint_limit; ++i)
		{
			point3f color;
			if (object_get_tint_color(object_index, i, &color))
			{
				// Tint queries return the three RGB components in a point.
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

// Stores the detail level at which the current player's view shows the object. Does nothing in other views.
// The caller, object_choose_loaded_detail_level, passes NONE if it can draw neither the wanted level nor the
// one shown last.
__declspec(noinline)
// @retail 0x4c640
void object_render_state_set_detail_level(long object_index, signed char detail_level)
{
	(void)&object_index;
	(void)&detail_level;
	if (current_view_is_player())
	{
		signed char *levels = NULL;
		long cache = object_cached_state_acquire(object_index);
		if (cache != NONE)
			levels = OBJECT_RENDER_STATE_AT(cache)->detail_levels;
		// As in the original, a failed acquisition would leave levels null here.
		levels[g_render_cache_view_index] = detail_level;
	}
}

// Returns the object's lighting record or null if no lighting is available.
// An object lit by a script uses the shared scripted record even if it has a parent.
// Otherwise an attached object uses its topmost parent's lighting. A lookup can evict another object's state.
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
void render_model_get_shown_sections(
	long object_index, long render_model_index, signed char *sections, byte detail_level)
{
	(void)&detail_level;
	signed char *current = NULL;
	s_render_model_tag_view *definition =
		(s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
	if (object_index != NONE)
		current = object_render_state_get_permutations(object_index);
	for (long i = 0; i < definition->region_count; ++i)
	{
		s_render_model_region_sections *region = &definition->regions[i];
		bool missing_current = current == NULL;
		long index = missing_current ? 0 : current[i];
		if (index != NONE PORT_AND(region->permutation_count > 0))
		{
			if (index < 0)
				index = 0;
			else if (index > region->permutation_count - 1)
				index = region->permutation_count - 1;
			s_render_model_permutation_sections *permutation = &region->permutations[index];
			sections[i] = (signed char)permutation->section_indices[detail_level];
		}
		else
			sections[i] = NONE;
	}
}

// With this off, an object's light takes each new sample at once instead of moving toward it. Scripts can change it.
bool g_object_lighting_blend_enabled = true;

s_lighting_record g_object_lighting_uncached_record;

long g_first_person_fallback_unit_index;

