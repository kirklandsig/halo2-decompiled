/* The renderer caches the depth comparison function and whether depth writes are enabled.
   Both device_state_write_cached and direct assignments update these values.
   In the matching build they are variables of their own, because the original's code needs them so. */

#ifndef RENDER_DEPTH_STATE_H
#define RENDER_DEPTH_STATE_H

#include "render_state_cache.h"

#if GAME_BUILD
#define g_render_state_depth_function (g_render_state_cache[_render_state_depth_function])
#define g_render_state_depth_write_enabled (g_render_state_cache[_render_state_depth_write_enabled])
#else
extern dword g_render_state_depth_function, g_render_state_depth_write_enabled;
#endif

#endif
