#ifndef RENDER_STATE_CACHE_H
#define RENDER_STATE_CACHE_H

#include "base_definitions.h"

/* The render state cache holds 0xa6 four-byte entries at g_render_state_cache.
   device_state_write_cached stores each state here before it sets it. */
extern dword g_render_state_cache[0xa6];

/* the entries that the game compares or sets itself */
enum e_render_state
{
	_render_state_alpha_blend_enabled = 59,
	_render_state_alpha_test_enabled = 60,
	_render_state_source_blend = 62,  /* blend factor of the color being drawn */
	_render_state_destination_blend = 63,  /* blend factor of the color already in the target */
	_render_state_color_write_mask = 67,  /* the color channels to write */
	_render_state_blend_operation = 74,  /* joins source and target */
	_render_state_polygon_offset_slope = 77,  /* how far a surface's slope pushes its depth back */
	_render_state_polygon_offset = 78,  /* how far a surface's depth is pushed back */
	_render_state_solid_offset_enabled = 81,  /* offsets the depth of filled polygons */
	_render_state_depth_clip_control = 82,  /* cuts off or clamps pixels outside the depth range */
	_render_state_stipple_enabled = 83,
	_render_state_fog_color = 138,
	_render_state_two_sided_lighting = 141,  /* back faces have lighting of their own */
	_render_state_depth_mode = 143,  /* 0 off, 2 by distance from the view */
	_render_state_stencil_enabled = 144,
	_render_state_cull_mode = 147,  /* the side of a polygon that is not drawn; 0 draws both */
	_render_state_depth_bias = 149,
	_render_state_dxt1_noise_enabled = 159,
};

#if GAME_BUILD // as separate globals these would never see what device_state_write_cached stores
// Using entry 57 in the check build changes the comparison register at screen_quad_draw_textures and screen_grid_draw_radial.
#define g_render_state_depth_function (g_render_state_cache[57]) /* D3DRS_ZFUNC */
// Using entry 64 in the check build changes the depth write register at screen_quad_draw_textures and screen_grid_draw_radial.
#define g_render_state_depth_write_enabled (g_render_state_cache[64]) /* D3DRS_ZWRITEENABLE */
#endif

#endif
