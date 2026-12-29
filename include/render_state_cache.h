/* Keeps a copy of the graphics device's render states and names their numbers and values.
   g_render_state_cache has one entry for each state, at the number that the device gives it (D3DRS_).
   e_render_state has the game's own names for some of them. The enums after it name values for these states, for
   D3DRS_SAMPLEALPHA and for the texture stage setting D3DTSS_ALPHAKILL.
   The cache tracks writes through device_state_write_cached and explicit updates. Direct device writes can bypass it. */

#ifndef RENDER_STATE_CACHE_H
#define RENDER_STATE_CACHE_H

#include "base_definitions.h"

enum e_render_state
{
	_render_state_depth_function = 57,
	_render_state_alpha_blend_enabled = 59,
	_render_state_alpha_test_enabled = 60,
	_render_state_source_blend = 62,  /* blend factor of the color being drawn */
	_render_state_destination_blend = 63,  /* blend factor of the color already in the target */
	_render_state_depth_write_enabled = 64,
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
	k_render_state_cache_count = 0xa6,
};

/* The value of _render_state_cull_mode that draws both sides of a polygon. The device names the others (D3DCULL_). */
enum { _cull_mode_none = 0 };

/* The channels in _render_state_color_write_mask, a byte for each */
enum
{
	k_color_write_blue = 1,
	k_color_write_rgb = 0x10101,
	k_color_write_alpha = 0x1000000,
	k_color_write_all = 0x1010101,
};

/* The value of D3DTSS_ALPHAKILL that leaves out pixels whose texture has an alpha of 0 */
enum { k_alpha_kill_on = 4 };

/* The value of D3DRS_SAMPLEALPHA for _stipple_mode_sample_alpha. The game sets no other but 0, for off. */
enum { k_sample_alpha_on = 0x110 };

/* What _render_state_depth_clip_control does with pixels outside the depth range */
enum
{
	_depth_clip_control_default = 0,
	k_depth_clip_control_cut = 1,
	k_depth_clip_control_clamp = 16,  /* moves them to the ends of the range */
};

/* The factors and operations of _render_state_source_blend, _render_state_destination_blend and
   _render_state_blend_operation that the code uses without a name of the graphics device (D3DBLEND_,
   D3DBLENDOP_). The target color is the one already there. */
enum
{
	k_blend_factor_zero = 0,
	k_blend_factor_source_color = 0x300,
	k_blend_factor_target_alpha = 0x304,
	k_blend_factor_target_color = 0x306,
	k_blend_factor_inverse_target_color = 0x307,
	k_blend_factor_inverse_constant_color = 0x8002,
	k_blend_operation_minimum = 0x8007,
	k_blend_operation_maximum = 0x8008,
	k_blend_operation_target_minus_source = 0x800b,
};

extern dword g_render_state_cache[k_render_state_cache_count];

#endif
