// @flags /O2 /Op /arch:SSE /Gr
#include "render_source_storage.h"
#include "render_state_cache.h"
/* RENDER_PASS_STATES.CPP: rasterizer render state helpers */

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

extern dword g_4b81fc[];
#define g_4b8464 (g_4b81fc[D3DRS_MULTISAMPLEMODE])
#define g_4b846c (g_4b81fc[D3DRS_SHADOWFUNC])

#if !GAME_BUILD // entries of the render state table in the whole game (render_state_cache.h)
dword g_4b8344;
dword g_4b8340;
dword g_4b8450;
dword g_4b8448;
dword g_4b8308;
#endif
dword g_5093b4;
byte g_47fe84 = 1;
#if !GAME_BUILD // an entry of the render state table in the whole game (render_state_cache.h)
dword g_4b8348;
#endif
long g_4c1a14;
byte g_509416;
/* the cache-flush request flag: byte +0x27038 of the arena g_487b10 (src/fullscreen_passes.cpp), inside the 0x20 bytes
   after its field_2701c that its own code never names (retail's 0x35aa0 reads and clears 0x4aeb48 = 0x487b10 +
   0x27038, verified at 0x35ac4 and 0x35ad0) */
struct s_render_memory_arena;
extern s_render_memory_arena g_487b10;
#define g_4aeb48 (*(bool *)((byte *)&g_487b10 + 0x27038))
extern long g_4858b8;
void surface_select_with_viewport(short index, short element, bool use_depth);

// Sets the render target and stipple state before the depth sorted records are drawn.
// @retail 0x35aa0
void sorted_records_draw_begin(void)
{
    g_4c1a14 = 0;
    g_509416 = 0;
    surface_select_with_viewport((short)g_4858b8, 0, true);
    if (g_4aeb48)
    {
        __asm wbinvd
        g_4aeb48 = false;
    }
    g_4b8348 = 1;
    D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
}

#if !GAME_BUILD // entries of the render state table in the whole game (render_state_cache.h)
dword g_4b82e8, g_4b82f4, g_4b82f8, g_4b8324;
#endif
dword const g_4506b8[12] = {32774,32774,32774,32774,32779,32775,32776,32774,32774,32774,0xffffffff,0xffffffff};
dword const g_4506e8[12] = {771,0,768,1,1,1,1,771,32770,32769,0xffffffff,0xffffffff};
dword const g_450718[12] = {770,774,774,1,1,1,1,1,32769,32770,0xffffffff,0xffffffff};

// Sets source, destination and operation of alpha blending for a blend mode, or turns it off for mode 10.
// @retail 0x142f0
void render_state_set_blend_mode(short mode)
{
    dword enabled = mode != 10;
    g_4b82e8 = enabled;
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, enabled);
    if (mode != 10)
    {
        dword source = g_450718[mode];
        g_4b82f4 = source;
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, source);
        dword destination = g_4506e8[mode];
        g_4b82f8 = destination;
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination);
        dword operation = g_4506b8[mode];
        g_4b8324 = operation;
        D3DDevice_SetRenderState(D3DRS_BLENDOP, operation);
    }
}

#pragma auto_inline(off)
// Writes the color of the vertices that follow, given as alpha, red, green, blue.
// @retail 0x48010
void immediate_vertex_set_color(real const *color)
{
    D3DDevice_SetVertexData4f(9, color[1], color[2], color[3], color[0]);
}
#pragma auto_inline(on)


#if !GAME_BUILD // entries of the render state table in the whole game (render_state_cache.h)
dword g_4b8334;
dword g_4b8330;
#endif


real g_4c9798[36];
/* fields of entry 9 of the 0x98-byte entries at 0x4b4b58 (src/render_targets.cpp), which retail's 0x494b0
   writes in place: 0x4b50c4, 0x4b50d8, 0x4b5130, 0x4b5134 and 0x4b5144 */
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
    bool flag94;
    byte flag95;
    byte unknown96[2];
};
extern s_render_target g_4b4b58[39];
#define g_4b5144 (*(byte *)&g_4b4b58[9].flag94)
#define g_4b50c4 (*(dword *)&g_4b4b58[9].sub_header[4])
#define g_4b50d8 (*(dword *)&g_4b4b58[9].elements[0][4])
#define g_4b5130 (*(dword *)&g_4b4b58[9].width)
#define g_4b5134 (*(dword *)&g_4b4b58[9].height)

PRIVATE real normalize(real value, real lower, real upper)
{
	return (value - lower) / (upper - lower);
}

// Sets the constants that stretch a window of the view over the whole 512 by 512 shadow map.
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

	g_4c9798[8] = 512.0f;
	g_4c9798[9] = 512.0f;
	g_4c9798[32] = scale_x;
	g_4c9798[33] = scale_y;
	g_4b50d8 = g_4b50c4 = g_4b5144 ? 0x1f1ff1ff : 0;
	g_4b5134 = g_4b5130 = 0x200;
	g_4c9798[10] = 16777215.0f;
	g_4c9798[11] = 1.0f;
	g_4c9798[34] = scale_x * left * -512.0f;
	g_4c9798[35] = scale_y * top * -512.0f;
	g_4ba014 |= 0x48;
	D3DDevice_SetVertexShaderConstantFast(-56, g_4c9798, 9);
}

// Sets the depth clip, multisample and polygon offset states for drawing into the shadow map.
// @retail 0x495e0
void shadow_map_states_begin(void)
{
	dword value = test_bit(g_4ba014, 4) ? 16 : 1;
	g_4b8344 = value;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, value);
	value = g_47fe84 ? 2 : 0;
	g_4b8464 = value;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, value);
	g_4b8340 = 1;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	real z_offset = 550.0f;
	g_4b8334 = *(dword *)&z_offset;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&z_offset);
	real z_slope = 2.0f;
	g_4b8330 = *(dword *)&z_slope;
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&z_slope);
}

// Turns the depth clip, polygon offset, multisample and depth bias states of the shadow map off again.
// @retail 0x496a0
void shadow_map_states_end(void)
{
	g_4b8344 = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_4b8340 = 0;
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	g_4b8464 = 0;
	D3DDevice_SetRenderState(D3DRS_MULTISAMPLEMODE, 0);
	g_4b8450 = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
}

// Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map.
// @retail 0x496f0
void shadow_compare_states_begin(void)
{
	g_4b846c = 0x204;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x204);
	g_4b8344 = 0x10;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
	g_4b8448 = g_5093b4;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, g_5093b4);
}

// Turns the shadow comparison off again and lets all color channels be written.
// @retail 0x49740
void shadow_compare_states_end(void)
{
	g_4b846c = 0x200;
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x200);
	g_4b8344 = 0;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	g_4b8308 = 0x1010101;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
}

struct s_cutscene_globals;
extern s_cutscene_globals *g_510c50;
real g_485b28[7];

// Sets the factor of each detail level from the view height, used to pick a pass of a material by distance.
// @retail 0x1beb0
void material_detail_update_scales(void)
{
    real height = (real)(g_4b9dd4 - g_4b9dd0);
    g_485b28[0] = 1.0f / height;
    g_485b28[1] = 0.0f / height;
    g_485b28[2] = 0.0f / height;
    g_485b28[3] = 2.0f / height;
    g_485b28[4] = 4.0f / height;
    g_485b28[5] = 0.0f / height;
    g_485b28[6] = 1.0f / height;
    if (g_510c50 && ((byte *)g_510c50)[5])
        g_485b28[6] *= 2.0f;
}

// Sets a texture stage to border or wrap addressing and to point or linear filtering by two flags.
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

extern byte *g_485a80;
bool texture_stage_try_typed_bitmap(short stage, long tag, long fallback, short fallback_index, short index);
bool texture_stage_try_tag_bitmap(long tag, short stage, short index);

/* sets a texture stage's bitmap from the tag (or the default one), then its
   sampler states unless the bitmap call reports a skip */
// @retail 0x47fd0
bool texture_stage_set_bitmap(long tag, short stage, short index, byte flags)
{
    bool result = tag != NONE ? texture_stage_try_typed_bitmap(stage, tag, 0, 1, index) :
        texture_stage_try_tag_bitmap(*(long *)(g_485a80 + 0x34), stage, index);
    if (!result)
        texture_stage_set_sampler_flags(stage, flags);
    return result;
}

/* byte +0x183 of the reset storage (0x485a47, include/reset_storage.h), in the bytes after unknown_485a44 that its
   own code does not name; 0x48ee0 stores its mode there (verified at 0x4914b) */
#define g_485a47 (g_reset_storage.unknown_485a45[2])
