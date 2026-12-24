/* OBJECT_RENDER_CACHE.H: the per-object render cache (the pool g_509434, records of 0x100 bytes) and the
   view it is read for (g_4ba050, the view's player index, NONE outside the players' views). */

#ifndef OBJECT_RENDER_CACHE_H
#define OBJECT_RENDER_CACHE_H

#include "base_definitions.h"
#include "data_array.h"

extern s_record_pool *g_509434;
extern dword g_4ba034;
extern long g_4ba050;
long __stdcall object_cached_state_acquire(long object_index);

/* whether the current view belongs to one of the four players */
inline bool current_view_is_player(void)
{
    bool result = false;
    if (g_4ba050 >= 0 && g_4ba050 < 4)
        result = true;
    return result;
}

/* a cache record by its index, NULL without one */
inline byte *cache_record_get(long cache_index)
{
    byte *record = NULL;
    if (cache_index != NONE)
        record = g_509434->data + (cache_index & 0xffff) * 0x100;
    return record;
}

/* the level an object's cache record was last drawn at in the current view (-1 outside the players' views) */
inline signed char cached_level_get(long object_index)
{
    signed char level = -1;
    if (current_view_is_player())
    {
        signed char *levels = NULL;
        long cache_index = object_cached_state_acquire(object_index);
        if (cache_index != NONE)
            levels = (signed char *)cache_record_get(cache_index) + 0xbc;
        level = levels[g_4ba050];
    }
    return level;
}

#endif
