#ifndef RENDER_STATE_CACHE_H
#define RENDER_STATE_CACHE_H

#include "base_definitions.h"

/* The render state cache holds 0xa6 four-byte entries at 0x4b81fc.
   0x222d0 stores each state here before it sets it. */
extern dword g_render_state_cache[0xa6];

#if GAME_BUILD // as separate globals these would never see what 0x222d0 stores
// Using entry 57 in the check build changes the comparison register at 0x34a90 and 0x34d90.
#define g_render_state_depth_function (g_render_state_cache[57]) /* D3DRS_ZFUNC */
// Using entry 64 in the check build changes the depth write register at 0x34a90 and 0x34d90.
#define g_render_state_depth_write_enabled (g_render_state_cache[64]) /* D3DRS_ZWRITEENABLE */
#endif

#endif
