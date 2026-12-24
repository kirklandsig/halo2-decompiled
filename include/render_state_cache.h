#ifndef RENDER_STATE_CACHE_H
#define RENDER_STATE_CACHE_H

#include "base_definitions.h"

/* The shadow copy of the render states: 0xa6 dwords at 0x4b81fc, indexed by
   D3DRENDERSTATETYPE. 0x222d0 stores each state here before it sets it, and
   retail keeps the 20 words below as entries of it. In the game build they are
   macros over it, so the readers see what 0x222d0 stored. The check build keeps
   them as separate globals, named for their retail addresses: folding them in
   moves the check build's data and costs matches (0x34a90, 0x34d90 and 0x185be0). */
extern dword g_render_state_cache[0xa6];

#if GAME_BUILD // as separate globals these would never see what 0x222d0 stores
#define g_render_state_depth_function (g_render_state_cache[57]) /* D3DRS_ZFUNC */
#define g_render_state_alpha_blend_enabled (g_render_state_cache[59]) /* D3DRS_ALPHABLENDENABLE */
#define g_render_state_alpha_test_enabled (g_render_state_cache[60]) /* D3DRS_ALPHATESTENABLE */
#define g_render_state_source_blend (g_render_state_cache[62]) /* D3DRS_SRCBLEND */
#define g_render_state_destination_blend (g_render_state_cache[63]) /* D3DRS_DESTBLEND */
#define g_render_state_depth_write_enabled (g_render_state_cache[64]) /* D3DRS_ZWRITEENABLE */
#define g_render_state_color_write_mask (g_render_state_cache[67]) /* D3DRS_COLORWRITEENABLE */
#define g_render_state_blend_operation (g_render_state_cache[74]) /* D3DRS_BLENDOP */
#define g_render_state_polygon_offset_slope (g_render_state_cache[77]) /* D3DRS_POLYGONOFFSETZSLOPESCALE */
#define g_render_state_polygon_offset (g_render_state_cache[78]) /* D3DRS_POLYGONOFFSETZOFFSET */
#define g_render_state_solid_offset_enabled (g_render_state_cache[81]) /* D3DRS_SOLIDOFFSETENABLE */
#define g_render_state_depth_clip_control (g_render_state_cache[82]) /* D3DRS_DEPTHCLIPCONTROL */
#define g_render_state_stipple_enabled (g_render_state_cache[83]) /* D3DRS_STIPPLEENABLE */
#define g_render_state_fog_color (g_render_state_cache[138]) /* D3DRS_FOGCOLOR */
#define g_render_state_two_sided_lighting (g_render_state_cache[141]) /* D3DRS_TWOSIDEDLIGHTING */
#define g_render_state_depth_mode (g_render_state_cache[143]) /* D3DRS_ZENABLE */
#define g_render_state_stencil_enabled (g_render_state_cache[144]) /* D3DRS_STENCILENABLE */
#define g_render_state_cull_mode (g_render_state_cache[147]) /* D3DRS_CULLMODE */
#define g_render_state_depth_bias (g_render_state_cache[149]) /* D3DRS_ZBIAS */
#define g_render_state_dxt1_noise_enabled (g_render_state_cache[159]) /* D3DRS_DXT1NOISEENABLE */
#endif

#endif
