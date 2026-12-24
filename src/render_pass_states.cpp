// @flags /O2 /Op /arch:SSE /Gr
/* Sets the states of the graphics device that several passes share: blend modes, the states for drawing a
   shadow map and for comparing with it, and the sampler states of a texture stage. It also keeps the
   factors by which the size of a thing on the screen decides how much detail its material gets. */

#include "render_source_storage.h"
#include "render_state_cache.h"
#include "base_definitions.h"
#include "reset_storage.h"
#include "camera_storage.h"
#include <xtl.h>
#include "sampler_state.h"
#include "globals.h"

PRIVATE bool test_bit(dword flags, long bit)
{
	return (flags >> bit) & 1;
}

extern dword g_render_state_cache[];

dword g_render_cull_mode;
byte g_render_shadow_multisample_enabled = 1;
long g_4c1a14;
byte g_509416;
/* The byte at 0x27038 of the render memory arena, inside its field_27020, asks for the processor's cache
   to be written back to memory. Only sorted_records_draw_begin uses it. */
struct s_render_memory_arena;
extern s_render_memory_arena g_render_memory_arena;
extern long g_render_main_target_index;
void surface_select_with_viewport(short index, short element, bool use_depth);

// Selects the main render target and turns stippling on before the depth sorted records are drawn. It also
// has the processor's cache written back if that was asked for.
// @retail 0x35aa0
void sorted_records_draw_begin(void)
{
    g_4c1a14 = 0;
    g_509416 = 0;
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    if ((*(bool *)((byte *)&g_render_memory_arena + 0x27038)))
    {
        __asm wbinvd
        (*(bool *)((byte *)&g_render_memory_arena + 0x27038)) = false;
    }
    g_render_state_cache[_render_state_stipple_enabled] = 1;
    D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
}

// The operation, the destination factor and the source factor of each blend mode, in the numbers of the
// graphics device. Modes 10 and 11 have none.
dword const g_render_blend_operation_table[12] = {32774,32774,32774,32774,32779,32775,32776,32774,32774,32774,0xffffffff,0xffffffff};
dword const g_render_blend_destination_factor_table[12] = {771,0,768,1,1,1,1,771,32770,32769,0xffffffff,0xffffffff};
dword const g_render_blend_source_factor_table[12] = {770,774,774,1,1,1,1,1,32769,32770,0xffffffff,0xffffffff};

// Sets source, destination and operation of alpha blending for a blend mode, or turns it off for mode 10.
// @retail 0x142f0
void render_state_set_blend_mode(short mode)
{
    dword enabled = mode != 10;
    g_render_state_cache[_render_state_alpha_blend_enabled] = enabled;
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, enabled);
    if (mode != 10)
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

// Kept out of line to match the original's code.
#pragma auto_inline(off)

// Writes the color of the vertices that follow, given as alpha, red, green, blue.
// @retail 0x48010
void immediate_vertex_set_color(real const *color)
{
    D3DDevice_SetVertexData4f(9, color[1], color[2], color[3], color[0]);
}

#pragma auto_inline(on)

/* The nine vertex shader constants, of four numbers each, for drawing into the shadow map and comparing
   with it. Numbers 8 to 11 are the size and the depth range of the map, 32 to 35 the scale and the offset
   of the window. */
real g_shadow_map_vertex_constants[36];

/* An entry of the table that render_targets.cpp keeps. Entry 9 is the shadow map. */
struct s_render_target
{
    byte unknown00[4];
    long sub_header[5];
    long elements[4][6];
    long element_count;
    byte unknown7c[4];
    long width, height;
    void *data;
    byte unknown8c[8];
    bool is_linear;
    byte flag95;
    byte unknown96[2];
};
extern s_render_target g_render_targets[39];

PRIVATE real normalize(real value, real lower, real upper)
{
	return (value - lower) / (upper - lower);
}

// Stretches a window of the view over the whole shadow map and sets the map to its full size of 512 by 512.
// Both rectangles hold x0, x1, y0, y1. 0x1f1ff1ff is that size as render_target_set_size packs it. Bit 6 of
// the view's flags tells light_shadow_receiver_pass_variant that the map has such a window.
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

	g_shadow_map_vertex_constants[8] = 512.0f;
	g_shadow_map_vertex_constants[9] = 512.0f;
	g_shadow_map_vertex_constants[32] = scale_x;
	g_shadow_map_vertex_constants[33] = scale_y;
	(*(dword *)&g_render_targets[9].elements[0][4]) = (*(dword *)&g_render_targets[9].sub_header[4]) = (*(byte *)&g_render_targets[9].is_linear) ? 0x1f1ff1ff : 0;
	(*(dword *)&g_render_targets[9].height) = (*(dword *)&g_render_targets[9].width) = 0x200;
	g_shadow_map_vertex_constants[10] = 16777215.0f;
	g_shadow_map_vertex_constants[11] = 1.0f;
	g_shadow_map_vertex_constants[34] = scale_x * left * -512.0f;
	g_shadow_map_vertex_constants[35] = scale_y * top * -512.0f;
	g_render_view_storage.flags |= 0x48;
	D3DDevice_SetVertexShaderConstantFast(-56, g_shadow_map_vertex_constants, 9);
}

// Sets the depth clip, multisample and polygon offset states for drawing into the shadow map. Bit 4 of the
// view's flags stands for the shadow of a single object.
// @retail 0x495e0
void shadow_map_states_begin(void)
{
	dword value = test_bit(g_render_view_storage.flags, 4) ? 16 : 1;
	g_render_state_cache[_render_state_depth_clip_control] = value;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, value);
	value = g_render_shadow_multisample_enabled ? 2 : 0;
	g_render_state_cache[D3DRS_MULTISAMPLEMODE] = value;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, value);
	g_render_state_cache[_render_state_solid_offset_enabled] = 1;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	real z_offset = 550.0f;
	g_render_state_cache[_render_state_polygon_offset] = *(dword *)&z_offset;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&z_offset);
	real z_slope = 2.0f;
	g_render_state_cache[_render_state_polygon_offset_slope] = *(dword *)&z_slope;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&z_slope);
}

// Turns the depth clip, polygon offset, multisample and depth bias states of the shadow map off again.
// @retail 0x496a0
void shadow_map_states_end(void)
{
	g_render_state_cache[_render_state_depth_clip_control] = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_render_state_cache[_render_state_solid_offset_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	g_render_state_cache[D3DRS_MULTISAMPLEMODE] = 0;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, 0);
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
}

// Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map.
// @retail 0x496f0
void shadow_compare_states_begin(void)
{
	g_render_state_cache[D3DRS_SHADOWFUNC] = 0x204;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x204);
	g_render_state_cache[_render_state_depth_clip_control] = 0x10;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
	g_render_state_cache[_render_state_cull_mode] = g_render_cull_mode;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, g_render_cull_mode);
}

// Turns the shadow comparison off again and lets all color channels be written.
// @retail 0x49740
void shadow_compare_states_end(void)
{
	g_render_state_cache[D3DRS_SHADOWFUNC] = 0x200;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x200);
	g_render_state_cache[_render_state_depth_clip_control] = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_render_state_cache[_render_state_color_write_mask] = 0x1010101;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
}

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
real g_material_detail_scales[7];

// Sets the factors that turn the size of a thing on the screen into a part of the view's height, one for each
// detail level of a material; material_choose_detail_pass compares the result with the limits of the
// material's passes. At levels 1, 2 and 5 the size does not count. At level 6 it counts double while a
// cutscene plays.
// @retail 0x1beb0
void material_detail_update_scales(void)
{
    real height = (real)(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
    g_material_detail_scales[0] = 1.0f / height;
    g_material_detail_scales[1] = 0.0f / height;
    g_material_detail_scales[2] = 0.0f / height;
    g_material_detail_scales[3] = 2.0f / height;
    g_material_detail_scales[4] = 4.0f / height;
    g_material_detail_scales[5] = 0.0f / height;
    g_material_detail_scales[6] = 1.0f / height;
    if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
        g_material_detail_scales[6] *= 2.0f;
}

// Sets the sampler states of a texture stage. Flag 1 gives border instead of wrap addressing, flag 2 point
// instead of linear filtering. The flags are read through a pointer to match the original's code.
// @retail 0x47ea0
void texture_stage_set_sampler_flags(short stage, byte flags)
{
	byte const *flags_reference = &flags;
	if (*flags_reference & 1)
	{
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
	}
	else
	{
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	}
	if (*flags_reference & 2)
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

extern byte *g_render_globals_definition;
bool texture_stage_try_typed_bitmap(short stage, long tag, long fallback, short fallback_index, short index);
bool texture_stage_try_tag_bitmap(long tag, short stage, short index);

/* Sets the bitmap of a texture stage from a tag, or the default bitmap for NONE, and then the sampler states.
   Returns true, and leaves the sampler states alone, while the bitmap is not loaded. */
// @retail 0x47fd0
bool texture_stage_set_bitmap(long tag, short stage, short index, byte flags)
{
    bool result = tag != NONE ? texture_stage_try_typed_bitmap(stage, tag, 0, 1, index) :
        texture_stage_try_tag_bitmap(*(long *)(g_render_globals_definition + 0x34), stage, index);
    if (!result)
        texture_stage_set_sampler_flags(stage, flags);
    return result;
}
