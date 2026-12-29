/* The renderer caches the depth comparison function and whether depth writes are enabled.
   With GAME_BUILD, direct assignments and device_state_write_cached update the same slots of g_render_state_cache.
   The checker leaves GAME_BUILD undefined when it compares functions with the original. That build needs
   separate variables to match the original's code. */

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
