/* The drawing cache keeps what the renderer knows of an object from frame to frame. Each player's view has
   its own last detail level and region choices. All views share the object's lighting and tint colors.
   A slot is an s_object_drawing_state in g_object_lighting_cache_pool, also called a render state. */

#ifndef OBJECT_RENDER_CACHE_H
#define OBJECT_RENDER_CACHE_H

#include "base_definitions.h"
#include "data_array.h"
#include "object_lighting_cache.h"
#include "object_drawing_state.h"

extern s_record_pool *g_object_lighting_cache_pool;
extern dword g_render_frame_number;
extern long g_render_cache_view_index;  /* NONE outside player views */
extern double g_render_time;  /* seconds since reset */
extern bool g_object_lighting_blend_enabled;
extern s_lighting_record g_object_lighting_uncached_record;  /* light for an object without a cache slot, overwritten on the next cache failure */
/* First-person unit to use if the camera script names none. NONE leaves the choice to the local player's view. */
extern long g_first_person_fallback_unit_index;

/* Tells whether the current view belongs to one of the four players. */
inline bool current_view_is_player(void)
{
	bool result = false;
	if (g_render_cache_view_index >= 0 && g_render_cache_view_index < k_render_view_limit)
		result = true;
	return result;
}

/* Returns a render state by its index, or NULL for NONE. */
inline s_object_drawing_state *object_drawing_state_get(long state_index)
{
	s_object_drawing_state *state = NULL;
	if (state_index != NONE)
		state = OBJECT_RENDER_STATE_AT(state_index);
	return state;
}

/* Returns this view's last detail level or NONE for a new slot or a nonplayer view.
   A player view requires a cache slot. */
inline signed char cached_level_get(long object_index)
{
	signed char level = NONE;
	if (current_view_is_player())
	{
		signed char *levels = NULL;
		long cache_index = object_cached_state_acquire(object_index);
		if (cache_index != NONE)
			levels = object_drawing_state_get(cache_index)->detail_levels;
		// As in the original, a failed acquisition would leave levels null here.
		level = levels[g_render_cache_view_index];
	}
	return level;
}

/* Returns true if the object can be drawn. It and all its parents must be neither hidden nor pending
   deletion. The optional output is true only if the object passes that test and is the current
   first-person unit. */
bool __fastcall object_can_be_rendered(long object_index, bool *is_first_person_unit);

/* Frees the draw lists and lets go of the cached object render states. */
void render_globals_teardown(void);

/* Resets the object render states, shadow marker count, object camera and sky cache for a new map. */
void render_reset_for_map(void);

/* Marks the cached object render states as unusable when the map ends. */
void render_close_map_states(void);

/* Packs the current tint colors into the slot named by the object, without checking who owns it.
   Does nothing for a cache index of NONE. Without force, the definition must have
   k_object_shows_change_colors_flag set in runtime_flags. */
void __fastcall object_render_state_update_colors(long object_index, bool force);

/* Returns the current player's cached permutations, or null without a player view or cache record. A new
   record starts with the object's current permutations in all four views. */
signed char *__fastcall object_render_state_get_permutations(long object_index);

/* Returns the lighting last computed for the object. An object lit by a script gets the shared scripted
   light, and an attached object gets its topmost parent's. Returns NULL if none has been computed.
   The lookup takes a cache slot if the object has none, which can evict another object's state.
   Unlike object_lighting_for_drawing, it neither reads baked lighting nor takes a new sample. */
s_lighting_record *__stdcall object_render_state_get_lighting(long object_index);

/* Writes one section index per region for detail_level 0 through 5, or NONE for a hidden region.
   Uses permutation zero in each region if object_index is NONE or the view has no cached choices. */
void __fastcall render_model_get_shown_sections(
	long object_index, long render_model_index, signed char *sections, byte detail_level);

#endif
