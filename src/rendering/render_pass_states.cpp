// @flags /O2 /Op /arch:SSE /Gr
/* Sets the graphics device states that several drawing passes share. Start at render_state_set_blend_mode
   for blending and shadow_map_states_begin for drawing a shadow map. shadow_compare_states_begin sets up
   the comparison with that map.
   This file also selects bitmaps and sampler settings, starts drawing records sorted by depth and sets the
   factors that turn an object's size on the screen into a choice of material detail.
   Render states are written twice, to g_render_state_cache for the renderer and to the device. */

#include "render_globals_definition.h"
#include "render_state_cache.h"
#include "base_definitions.h"
#include <xtl.h>
#include "sampler_state.h"
#include "globals.h"
#include "render_memory.h"
#include "render_mode_pass.h"
#include "render_device.h"
#include "cutscene_state.h"
#include "depth_of_field_layers.h"
#include "render_targets.h"
#include "vertex_inputs.h"
#include "bitmap_sequences.h"

/* Values of device states that are set only for shadow maps */
enum
{
	k_multisample_mode_off = 0,
	k_multisample_mode_four_samples = 2,  /* for each pixel of the back buffer */
	k_shadow_compare_off = 0x200,  /* in D3DRS_SHADOWFUNC */
};

// Tells whether a flag is set, by the number of its bit.
PRIVATE bool test_bit(dword flags, long bit)
{
	return (flags >> bit) & 1;
}

dword g_render_cull_mode;
byte g_render_shadow_multisample_enabled = 1;
// sorted_records_draw_begin clears both values and nothing reads them, so the code does not tell what they were for.
// The names are their addresses in the original program.
long g_4c1a14;
byte g_509416;

// Selects the main render target and turns on stippling before drawing the records sorted by depth.
// Stippling represents opacity by drawing a pattern of pixels. The processor also writes back its
// cache if requested.
// @retail 0x35aa0
void sorted_records_draw_begin(void)
{
	g_4c1a14 = 0;
	g_509416 = 0;
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	if (g_render_memory_arena.writes_back_cache)
	{
		__asm wbinvd
		g_render_memory_arena.writes_back_cache = false;
	}
	g_render_state_cache[_render_state_stipple_enabled] = 1;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
}

// The operation, the destination factor and the source factor of each blend mode, in the order of
// e_render_blend_mode. The last two slots are placeholders. _blend_mode_off skips the lookup
// and the enum names no mode for slot 11.
dword const g_render_blend_operation_table[k_blend_mode_table_count] = {
	D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD,
	k_blend_operation_target_minus_source, k_blend_operation_minimum, k_blend_operation_maximum,
	D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD, 0xffffffff, 0xffffffff
};
dword const g_render_blend_destination_factor_table[k_blend_mode_table_count] = {
	D3DBLEND_INVSRCALPHA, k_blend_factor_zero, k_blend_factor_source_color, D3DBLEND_ONE,
	D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_ONE,
	D3DBLEND_INVSRCALPHA, k_blend_factor_inverse_constant_color, D3DBLEND_CONSTANTCOLOR, 0xffffffff, 0xffffffff
};
dword const g_render_blend_source_factor_table[k_blend_mode_table_count] = {
	D3DBLEND_SRCALPHA, k_blend_factor_target_color, k_blend_factor_target_color, D3DBLEND_ONE,
	D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_ONE,
	D3DBLEND_ONE, D3DBLEND_CONSTANTCOLOR, k_blend_factor_inverse_constant_color, 0xffffffff, 0xffffffff
};

// Sets source, destination and operation of alpha blending for a blend mode, or turns it off.
// @retail 0x142f0
void render_state_set_blend_mode(short mode)
{
	dword enabled = mode != _blend_mode_off;
	g_render_state_cache[_render_state_alpha_blend_enabled] = enabled;
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, enabled);
	if (mode != _blend_mode_off)
	{
		dword source = g_render_blend_source_factor_table[mode];
		g_render_state_cache[_render_state_source_blend] = source;
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, source);
		dword destination = g_render_blend_destination_factor_table[mode];
		g_render_state_cache[_render_state_destination_blend] = destination;
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination);
		dword operation = g_render_blend_operation_table[mode];
		g_render_state_cache[_render_state_blend_operation] = operation;
		D3DDevice_SetRenderState(D3DRS_BLENDOP, operation);
	}
}

#pragma auto_inline(off)

// Writes the color of the vertices that follow, given as alpha, red, green, blue.
// @retail 0x48010
void immediate_vertex_set_color(real const *color)
{
	D3DDevice_SetVertexData4f(k_vertex_attribute_color, color[1], color[2], color[3], color[0]);
}

#pragma auto_inline(on)

/* The nine vertex shader constants, of four numbers each, for drawing into the shadow map and comparing
   with it */
real g_shadow_map_vertex_constants[k_shadow_row_count * k_shadow_row_width];

// Gives the place of a value in a range, 0 at the lower bound and 1 at the upper. Values outside the range
// are not clamped. Nothing calls this function. shadow_map_fit_window writes the same division out.
PRIVATE real normalize(real value, real lower, real upper)
{
	return (value - lower) / (upper - lower);
}

// Stretches the part of the light's picture inside window over the full 512 by 512 shadow map.
// Also sets the target back to that size, since light_shadow_set_constants can choose a smaller one.
// bounds covers the whole picture. window covers the projected sphere around an object's shadow
// marker, clipped to that picture. Both rectangles give x0, x1, y0, y1 in that order.
// The horizontal coordinate runs in reverse.
// The fitted map enables filtering and can select _shadow_receiver_marked_object in light_shadow_receiver_pass_variant.
// @retail 0x494b0
void shadow_map_fit_window(real const *window, real const *bounds)
{
	real width = bounds[1] - bounds[0];
	real left = 1.0f - (window[0] - bounds[0]) / width;
	real right = 1.0f - (window[1] - bounds[0]) / width;
	real height = bounds[3] - bounds[2];
	real top = (window[2] - bounds[2]) / height;
	real bottom = (window[3] - bounds[2]) / height;
	real scale_x = 1.0f / (right - left);
	real scale_y = 1.0f / (bottom - top);

	// The shader takes k_shadow_map_size as a real on each axis.
	g_shadow_map_vertex_constants[k_shadow_row_map_size] = 512.0f;
	g_shadow_map_vertex_constants[k_shadow_row_map_size + 1] = 512.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window] = scale_x;
	g_shadow_map_vertex_constants[k_shadow_row_window + 1] = scale_y;
	g_render_targets[_render_target_shadow_map].level_surfaces[0][_resource_header_size] =
		g_render_targets[_render_target_shadow_map].texture_header[_resource_header_size] =
		g_render_targets[_render_target_shadow_map].is_linear ? k_shadow_map_packed_size : 0;
	g_render_targets[_render_target_shadow_map].height =
		g_render_targets[_render_target_shadow_map].width = k_shadow_map_size;
	g_shadow_map_vertex_constants[k_shadow_row_map_size + 2] = k_maximum_depth;
	g_shadow_map_vertex_constants[k_shadow_row_map_size + 3] = 1.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window + 2] = scale_x * left * -512.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window + 3] = scale_y * top * -512.0f;
	g_render_view_storage.flags |= (1 << _view_light_fits_shadow_map_bit) | (1 << _view_light_filters_shadow_bit);
	D3DDevice_SetVertexShaderConstantFast(_vertex_constant_shadow_map, g_shadow_map_vertex_constants, k_shadow_row_count);
}

// Sets the states for drawing into the shadow map: polygon offset and what happens to depths outside the range.
// Object shadows clamp them to its ends and other shadows discard them.
// Also asks for four samples a pixel if g_render_shadow_multisample_enabled is set, or turns multisampling off
// otherwise. This has no effect because the state counts for the back buffer only, and the shadow map is the
// target already. Other targets have a state of their own, which the game never sets.
// @retail 0x495e0
void shadow_map_states_begin(void)
{
	dword value = test_bit(g_render_view_storage.flags, _view_light_is_object_shadow_bit) ?
		k_depth_clip_control_clamp : k_depth_clip_control_cut;
	g_render_state_cache[_render_state_depth_clip_control] = value;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, value);
	value = g_render_shadow_multisample_enabled ? k_multisample_mode_four_samples : k_multisample_mode_off;
	g_render_state_cache[D3DRS_MULTISAMPLEMODE] = value;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, value);
	g_render_state_cache[_render_state_solid_offset_enabled] = 1;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	// Pushes the depths back a little so that a lit surface does not shadow itself.
	// The device takes the bits of each floating-point offset as a dword.
	real z_offset = 550.0f;
	g_render_state_cache[_render_state_polygon_offset] = *(dword *)&z_offset;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&z_offset);
	real z_slope = 2.0f;
	g_render_state_cache[_render_state_polygon_offset_slope] = *(dword *)&z_slope;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&z_slope);
}

// Restores depth clipping and disables polygon offset and multisampling.
// Also clears the depth bias, which shadow_map_states_begin leaves alone.
// @retail 0x496a0
void shadow_map_states_end(void)
{
	g_render_state_cache[_render_state_depth_clip_control] = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_render_state_cache[_render_state_solid_offset_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	g_render_state_cache[D3DRS_MULTISAMPLEMODE] = k_multisample_mode_off;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, k_multisample_mode_off);
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
}

// Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map.
// @retail 0x496f0
void shadow_compare_states_begin(void)
{
	g_render_state_cache[D3DRS_SHADOWFUNC] = D3DCMP_GREATER;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, D3DCMP_GREATER);
	g_render_state_cache[_render_state_depth_clip_control] = k_depth_clip_control_clamp;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, k_depth_clip_control_clamp);
	g_render_state_cache[_render_state_cull_mode] = g_render_cull_mode;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, g_render_cull_mode);
}

// Turns the shadow comparison off again and lets all color channels be written.
// @retail 0x49740
void shadow_compare_states_end(void)
{
	g_render_state_cache[D3DRS_SHADOWFUNC] = k_shadow_compare_off;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, k_shadow_compare_off);
	g_render_state_cache[_render_state_depth_clip_control] = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_render_state_cache[_render_state_color_write_mask] = k_color_write_all;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_all);
}

real g_material_detail_scales[k_material_detail_level_count];

// Sets the factor of each detail level for the height of the current view. material_choose_detail_pass multiplies
// a size on the screen by it to get a fraction of that height. Levels 1 and 2 have a factor of zero. With it a
// material uses its first group of passes without a positive threshold, or else its last group. The groups start
// with the best detail.
// _material_detail_always_best skips the comparison and _material_detail_cutscene doubles the fraction during
// a cutscene.
// @retail 0x1beb0
void material_detail_update_scales(void)
{
	real height = (real)(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
	g_material_detail_scales[0] = 1.0f / height;
	g_material_detail_scales[1] = 0.0f / height;
	g_material_detail_scales[2] = 0.0f / height;
	g_material_detail_scales[3] = 2.0f / height;
	g_material_detail_scales[4] = 4.0f / height;
	g_material_detail_scales[_material_detail_always_best] = 0.0f / height;
	g_material_detail_scales[_material_detail_cutscene] = 1.0f / height;
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
		g_material_detail_scales[_material_detail_cutscene] *= 2.0f;
}

// Sets how a texture stage samples its bitmap. The flags select a border instead of repeating the bitmap
// and the nearest pixel instead of a blend. The same filter choice applies between mipmaps, the smaller
// copies of the bitmap. Sets four sampling controls to zero. Maximum anisotropy limits how much
// filtering can differ between directions. Mipmap bias shifts the choice of mipmap, and the
// maximum level limits that choice. Color sign controls which color channels use signed values.
// Turns off alpha kill, which discards pixels whose texture has zero alpha.
// The flags are read through a pointer to match the original's code.
// @retail 0x47ea0
void texture_stage_set_sampler_flags(short stage, byte flags)
{
	byte const *flags_reference = &flags;
	if (*flags_reference & k_sampler_border_flag)
	{
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
	}
	else
	{
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	}
	if (*flags_reference & k_sampler_point_filter_flag)
	{
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_POINT);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_POINT);
	}
	else
	{
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	}
	sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
	sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
}

/* Requests a flat (two-dimensional) bitmap for a texture stage and returns true if the request yields no
   texture yet. In that case the sampler settings stay unchanged. Otherwise it sets them and returns false.
   A nonnegative index wraps at the bitmap count. A tag of NONE selects round_spot.
   For an explicit tag, use a nonnegative index. An empty group or a ready bitmap of a different
   type selects bitmap 1 of the default flat bitmap tag.
   The round spot has no such fallback. Even a missing round spot sets the sampler and returns false. */
// @retail 0x47fd0
bool texture_stage_set_bitmap(long tag, short stage, short index, byte flags)
{
	bool result = tag != NONE ? texture_stage_try_typed_bitmap(stage, tag, _bitmap_type_flat, k_default_flat_bitmap_index, index) :
		texture_stage_try_tag_bitmap(render_globals_get()->round_spot.tag_index, stage, index);
	if (!result)
		texture_stage_set_sampler_flags(stage, flags);
	return result;
}
