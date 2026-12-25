/* What the renderer keeps of each object from frame to frame: records of 0x100 bytes in the pool
   g_object_lighting_cache_pool. Some of it is kept for each player's view; g_render_cache_view_index is the
   player of the current view, NONE outside the players' views. */

#ifndef OBJECT_RENDER_CACHE_H
#define OBJECT_RENDER_CACHE_H

#include "base_definitions.h"
#include "data_array.h"
#include "object_lighting_cache.h"

extern s_record_pool *g_object_lighting_cache_pool;
extern dword g_render_frame_number;
extern long g_render_cache_view_index;

/* Tells whether the current view belongs to one of the four players. */
inline bool current_view_is_player(void)
{
    bool result = false;
    if (g_render_cache_view_index >= 0 && g_render_cache_view_index < 4)
        result = true;
    return result;
}

/* Returns a cache record by its index, or NULL for NONE. */
inline byte *cache_record_get(long cache_index)
{
    byte *record = NULL;
    if (cache_index != NONE)
        record = g_object_lighting_cache_pool->data + (cache_index & 0xffff) * 0x100;
    return record;
}

/* Returns the last detail level for this view, or -1 for a new record or a nonplayer view. */
inline signed char cached_level_get(long object_index)
{
    signed char level = -1;
    if (current_view_is_player())
    {
        signed char *levels = NULL;
        long cache_index = object_cached_state_acquire(object_index);
        if (cache_index != NONE)
            levels = (signed char *)cache_record_get(cache_index) + 0xbc;
        level = levels[g_render_cache_view_index];
    }
    return level;
}

struct s_lighting_record;

/* Tells whether neither the object nor a parent is hidden. out, which may be null, gets whether it is the
   object seen in first person, false for a hidden one. */
bool __fastcall object_can_be_rendered(long object_index, bool *out);

/* Frees the draw lists and lets go of the cached object render states. */
void render_globals_teardown(void);

/* Resets the object render states, shadow marker count, object camera and sky cache for a new map. */
void render_reset_for_map(void);

/* Marks the cached object render states as unusable when the map ends. */
void render_close_map_states(void);

/* Copies the object's current tint colors, packed, to its render state if it has one. */
void __fastcall object_render_state_update_colors(long object_index, bool force);

/* Returns the current player's cached permutations, or null without a player view or cache record. A new
   record starts with the object's current permutations in all four views. */
signed char *__fastcall object_render_state_get_permutations(long object_index);

/* Returns the lighting last computed for the object, or for its topmost parent if it has one, or null if
   there is none. Objects with bit 24 of their flags set share one record in g_object_globals. */
byte *__stdcall object_render_state_get_lighting(long object_index);

/* Gives the section to draw for each region of a model at a detail level, 0xff for a region with nothing
   to draw. */
void __fastcall render_model_get_shown_sections(long object_index, long tag, signed char *output, byte level);

extern double g_render_time;
extern bool g_object_lighting_blend_enabled;
extern s_lighting_record g_object_lighting_uncached_record;
extern long g_first_person_fallback_unit_index;

#endif
