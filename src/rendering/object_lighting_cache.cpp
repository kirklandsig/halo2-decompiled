// @flags /O2 /arch:SSE /Gr
/* Finds the lighting an object is drawn with and gives objects their slots in the drawing cache. The cache has
   256 records of type s_object_drawing_state, also called render states. Each keeps an object's lighting, tint
   colors, detail levels and model permutations from frame to frame.
   The first function is a separate subject. It chooses the unit through whose eyes the view is drawn. */

#include "first_person_render_models.h"
#include "object_tag_definitions.h"
#include "tag_links.h"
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
#include "object_placement_flags.h"
#include "object_surface_lighting.h"
#include "camera_modes.h"
#include "first_person_users.h"
#include "local_player_lookup.h"
#include "camera_scripting_view.h"
#include "record_pool.h"

#include "object_lighting_update.h"

#define k_age_if_frame_went_back 1000.0f

// Finds the unit through whose eyes the view is drawn and collects its first-person models, four at most. A
// unit named by the camera script or by g_first_person_fallback_unit_index goes first, without models.
// @retail 0x3d2c0
void first_person_render_models_update()
{
	g_first_person_render_models.object_index = NONE;
	g_first_person_render_models.model_count = 0;
	g_first_person_render_models.object_index = camera_scripting_get_first_person_unit();
	if (g_first_person_render_models.object_index == NONE)
	{
		g_first_person_render_models.object_index = g_first_person_fallback_unit_index;
		// View type zero is _camera_view_first_person.
		if (g_first_person_render_models.object_index == NONE &&
			g_render_view_storage.view_context.local_user != NONE &&
			!camera_get_view_type(g_render_view_storage.view_context.local_user))
		{
			long unit = local_player_is_active(g_render_view_storage.view_context.local_user) ?
				PLAYER_DATUM_AT(g_local_player_assignments->players_by_user[
					g_render_view_storage.view_context.local_user])->unit_index : NONE;
			g_first_person_render_models.object_index = unit;
			g_first_person_render_models.model_count = first_person_weapons_get_models(
				g_render_view_storage.view_context.local_user, unit, k_first_person_model_limit,
				g_first_person_render_models.models);
		}
	}
}

// Returns the lighting to draw the object with: the scripted lighting, a record stored in the level, or that
// of the root (the object itself or its topmost parent). Attached objects share the root's lighting.
// Without a cache record it uses shared temporary storage.
// screen_size is the projected diameter of the bounding sphere in pixels, scaled for split-screen.
// @retail 0x3db00
s_lighting_record *object_lighting_for_drawing(long object_index, real screen_size)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (OBJECT_IS_LIT_BY_SCRIPT(object))
		return SCRIPTED_LIGHTING_GET();
	short baked_index = object->baked_lighting_index;
	if (baked_index != NONE)
		return (s_lighting_record *)g_loaded_level_section->baked_lighting_entries[baked_index].lighting;
	long root_index = object_get_root(object_index);
	long cache_index = object_cached_state_acquire(root_index);
	if (cache_index != NONE)
	{
		s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(cache_index);
		if (root_index == object_index)
			object_render_state_update_lighting(cache_index, object_index, screen_size);
		else
		{
			// Only the root takes samples. Give the child the root's current light as both ends of its blend.
			long child_cache_index = object_cached_state_acquire(object_index);
			if (child_cache_index != NONE)
			{
				s_object_drawing_state *child_state = OBJECT_RENDER_STATE_AT(child_cache_index);
				child_state->inputs.lighting = state->inputs.lighting;
				child_state->target_light = state->light;
				child_state->light = state->light;
			}
		}
		return &state->inputs.lighting;
	}
	s_object_common_datum *root = OBJECT_DATUM_AT(root_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[root->definition_index & k_tag_index_mask].bytes;
	long takes_several_samples = 0;
	if ((bool)((root->object_flags >> _object_takes_several_light_samples_bit) & 1))
		takes_several_samples = 1;
	if ((bool)((definition->flags >> _object_definition_takes_several_light_samples_bit) & 1))
		takes_several_samples |= 1;
	s_light_sample sample;
	// The 1 is hits_objects. The rays can hit any type of object with lightmap models, not only scenery and machines.
	object_lighting_sample_environment(root_index, 1, &sample);
	object_lighting_build_record(definition->object_type, &sample, takes_several_samples, &g_object_lighting_uncached_record);
	return &g_object_lighting_uncached_record;
}

// Returns the index of the object's render state or NONE if no slot is available.
// Reuses the object's slot if it still owns it. Otherwise takes a free slot or, if the cache is full,
// the slot whose object was drawn the longest ago. Negative ages count as 1000 frames.
// A new state has default lighting and the object's present permutations for each of the four views.
// @retail 0x3ddd0
long __stdcall object_cached_state_acquire(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long cache_index = object->lighting_cache_index;
	long result = NONE;
	bool initialize = false;
	// Eviction leaves the old owner's cache index in place. Check who owns the slot now.
	if (cache_index != NONE && OBJECT_RENDER_STATE_AT(cache_index)->object_index == object_index)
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
			// When several slots tie for oldest, the first gets reused.
			real oldest = -k_real_max;
			long index = data_datum_index(g_object_lighting_cache_pool,
				record_pool_get_next_used_index(g_object_lighting_cache_pool, 0));
			while (index != NONE)
			{
				// The pool walk uses the slot directly for both the address and the next search.
				long slot = index & k_record_pool_index_mask;
				s_object_drawing_state *state = (s_object_drawing_state *)(g_object_lighting_cache_pool->data +
					slot * (long)sizeof(s_object_drawing_state));
				real age = (real)((long)g_render_frame_number - (long)state->last_drawn_frame);
				if (age < 0.0f)
					age = k_age_if_frame_went_back;
				if (age > oldest)
				{
					oldest = age;
					result = index;
				}
				index = data_datum_index(g_object_lighting_cache_pool,
					record_pool_get_next_used_index(g_object_lighting_cache_pool, index == NONE ? 0 : slot + 1));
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
		s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(result);
		if (initialize)
		{
			// The new owner starts without a light sample.
			state->object_index = object_index;
			state->last_sample_frame = NONE;
			state->last_drawn_frame = NONE;
			state->has_light = false;
			state->has_lighting = false;
			render_context_initialize(&state->inputs);
			state->inputs.object_index = object_index;
			state->inputs.read_function_value = object_get_function_value_or_zero;
			*(long *)state->detail_levels = NONE;  // all four
			// Every view starts with the same model permutations.
			long region_count;
			byte *permutations;
			object_get_region_arrays(object_index, &region_count, &permutations, NULL, NULL);
			for (long i = 0; i < k_render_view_limit; ++i)
				memcpy(state->permutations[i], permutations, region_count);
			object->lighting_cache_index = result;
			object_render_state_update_colors(object_index, true);
		}
	}
	return result;
}
