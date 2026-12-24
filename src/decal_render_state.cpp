// @flags /O2 /Gr /arch:SSE
/* The state that the graphics device draws decals with. Decals are drawn in seven layers, and each layer
   mixes them with the picture in its own way. */

#include "base_definitions.h"
#include "reset_storage.h"
#include "shader_storage.h"
#include <xtl.h>
#include "sampler_state.h"
#include <string.h>

#if GAME_BUILD
#include <new.h>
#include "shader_cache.h"

// The start-up code of the original builds the shader cache in place. The PC version does it here, as nothing
// later would.
typedef char assert_shader_cache_storage[sizeof(s_shader_cache) == sizeof(g_shader_storage.binding_cache) ? 1 : -1];

struct c_shader_cache_initializer
{
    c_shader_cache_initializer() { ::new (g_shader_storage.binding_cache) s_shader_cache; }
};

static c_shader_cache_initializer g_shader_cache_initializer;
#endif

struct s_render_reset_state;
struct s_shader_cache;
extern bool g_decal_color_pending;
extern byte g_decal_current_color[4];
extern long g_decal_current_bitmap_index, g_decal_current_bitmap_tag_index, g_decal_current_layer;
extern byte g_render_shader_state_dirty;
extern long g_render_main_target_index;
extern byte *g_render_globals_definition;
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern D3DResource *g_decal_vertex_buffer;
struct s_bitmap_element;
void shader_state_reset(s_render_reset_state *state);
s_bitmap_element *bitmap_tag_get_bitmap(long tag, short bitmap);
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);
void surface_select_with_viewport(short target, short element, bool depth);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);
dword vertex_shader_select_global(long index);
void vertex_stream_add(s_shader_cache *state, long a, long b, long c, byte const *descriptor);
void __stdcall vertex_shader_apply(void *state);
extern byte const g_vertex_stream_descriptor_table[63][21];

// Sets the texture, depth, blend and shader states that the decals of one layer are drawn with. Layers 0, 1
// and 5 cover the picture by their alpha, 2 and 3 multiply it (2 by twice the decal), and 4 keeps the
// brighter of the two. Layer 6 draws plain red without a depth test.
// @retail 0x43a40
void __stdcall decal_layer_set_render_state(long mode)
{
    g_decal_current_layer = mode;
    g_decal_current_bitmap_tag_index = NONE;
    g_decal_current_bitmap_index = 0;
    *(dword *)g_decal_current_color = 0;
    g_decal_color_pending = true;
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    long tag = *(long *)(g_render_globals_definition + 0x64);
    if (tag != NONE)
    {
        s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, 1);
        if (bitmap) texture_stage_bind_bitmap(0, bitmap, 0.0f);
    }
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 2);
    sampler_state_write(0, D3DTSS_MINFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    if (mode != 6)
    {
        device_state_write_cached(D3DRS_CULLMODE, 0x901);
        device_state_write_cached(D3DRS_ZENABLE, 2);
        device_state_write_cached(D3DRS_ZFUNC, 0x203);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
        device_state_write_cached(D3DRS_ZBIAS, 0);
    }
    else
    {
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_ZENABLE, 0);
        // Written this way to match the original's code.
#pragma inline_depth(0)
        device_state_write_cached(D3DRS_ZFUNC, 0x207);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 1);
#pragma inline_depth(255)
        device_state_write_cached(D3DRS_ZBIAS, 0);
    }
    switch (mode)
    {
    case 0:
    case 1:
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8040000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xf150000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0xc1c1c00;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    case 2:
    case 3:
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[1] = ((mode == 2 ? 0xa0 : 0x20) << 8) | 0x81c003c;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 0x306);
        device_state_write_cached(D3DRS_DESTBLEND, mode == 2 ? 0x300 : 0);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    case 4:
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8040000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc1c0000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 1);
        device_state_write_cached(D3DRS_BLENDOP, 0x8008);
        break;
    case 5:
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
        g_render_pixel_shader_definition.PSConstant0[0] = 0xff;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8040501;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xcd;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x38140000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0x182b200b;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xd00;
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1c0d0000;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xf140000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0xc0d1c00;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    default:
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 0;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0xff0000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 1;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        break;
    }
    if (mode != 6)
    {
        // The offset moves the decals toward the viewer, off the surfaces they lie on.
        device_state_write_cached(D3DRS_SOLIDOFFSETENABLE, 1);
        real offset = -200.0f;
        device_state_write_cached(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&offset);
        real slope = 0.0f;
        device_state_write_cached(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&slope);
    }
    else
    {
        device_state_write_cached(D3DRS_SOLIDOFFSETENABLE, 0);
    }
    vertex_shader_select_global(3);
    vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, (long)g_decal_vertex_buffer, 16, 0, g_vertex_stream_descriptor_table[45]);
    vertex_shader_apply(g_shader_storage.binding_cache);
}
