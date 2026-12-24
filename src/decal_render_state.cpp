// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "reset_storage.h"
#include "shader_storage.h"
#include <xtl.h>
#include "sampler_state.h"
#include <string.h>

#if GAME_BUILD
#include <new.h>
#include "shader_cache.h"

// Retail's start-up (0x4612b0, by 0x3762f0) constructs the shader cache in place, and nothing later does.
typedef char assert_shader_cache_storage[sizeof(s_shader_cache) == sizeof(g_shader_storage.data) ? 1 : -1];

struct c_shader_cache_initializer
{
    c_shader_cache_initializer() { ::new (g_shader_storage.data) s_shader_cache; }
};

static c_shader_cache_initializer g_shader_cache_initializer;
#endif

struct s_render_reset_state;
struct s_shader_cache;
extern bool g_4c8780;
extern byte g_4c8784[4];
extern long g_4c8788, g_4c878c, g_4c8790;
extern byte g_4670bc;
extern long g_4858b8;
extern byte *g_485a80;
extern D3DPIXELSHADERDEF g_484f68;
extern D3DResource *g_509444;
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
extern byte const g_43f408[63][21];

// Sets the texture, depth, blend and shader states that the decals of one layer are drawn with.
// @retail 0x43a40
void __stdcall decal_layer_set_render_state(long mode)
{
    g_4c8790 = mode;
    g_4c878c = NONE;
    g_4c8788 = 0;
    *(dword *)g_4c8784 = 0;
    g_4c8780 = true;
    g_4670bc = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    surface_select_with_viewport((short)g_4858b8, 0, true);
    long tag = *(long *)(g_485a80 + 0x64);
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
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        g_484f68.PSRGBInputs[0] = 0x8040000;
        g_484f68.PSRGBOutputs[0] = 0xc0;
        g_484f68.PSAlphaInputs[0] = 0x18140000;
        g_484f68.PSAlphaOutputs[0] = 0xc0;
        g_484f68.PSFinalCombinerInputsABCD = 0xf150000;
        g_484f68.PSFinalCombinerInputsEFG = 0xc1c1c00;
        pixel_shader_apply(&g_484f68);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    case 2:
    case 3:
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11002;
        g_484f68.PSAlphaInputs[0] = 0x18140000;
        g_484f68.PSAlphaOutputs[0] = 0xc0;
        g_484f68.PSRGBInputs[1] = ((mode == 2 ? 0xa0 : 0x20) << 8) | 0x81c003c;
        g_484f68.PSRGBOutputs[1] = 0xc00;
        g_484f68.PSFinalCombinerInputsABCD = 0xc;
        g_484f68.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_484f68);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 0x306);
        device_state_write_cached(D3DRS_DESTBLEND, mode == 2 ? 0x300 : 0);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    case 4:
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        g_484f68.PSRGBInputs[0] = 0x8040000;
        g_484f68.PSRGBOutputs[0] = 0xc0;
        g_484f68.PSAlphaInputs[0] = 0x18140000;
        g_484f68.PSAlphaOutputs[0] = 0xc0;
        g_484f68.PSFinalCombinerInputsABCD = 0xc1c0000;
        g_484f68.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_484f68);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 1);
        device_state_write_cached(D3DRS_BLENDOP, 0x8008);
        break;
    case 5:
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11002;
        g_484f68.PSConstant0[0] = 0xff;
        g_484f68.PSRGBInputs[0] = 0x8040501;
        g_484f68.PSRGBOutputs[0] = 0xcd;
        g_484f68.PSAlphaInputs[0] = 0x38140000;
        g_484f68.PSAlphaOutputs[0] = 0xc0;
        g_484f68.PSRGBInputs[1] = 0x182b200b;
        g_484f68.PSRGBOutputs[1] = 0xd00;
        g_484f68.PSAlphaInputs[1] = 0x1c0d0000;
        g_484f68.PSAlphaOutputs[1] = 0xc0;
        g_484f68.PSFinalCombinerInputsABCD = 0xf140000;
        g_484f68.PSFinalCombinerInputsEFG = 0xc0d1c00;
        pixel_shader_apply(&g_484f68);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        break;
    default:
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 0;
        g_484f68.PSCombinerCount = 0x11001;
        g_484f68.PSFinalCombinerConstant0 = 0xff0000;
        g_484f68.PSFinalCombinerInputsABCD = 1;
        g_484f68.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_484f68);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        break;
    }
    if (mode != 6)
    {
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
    vertex_stream_add((s_shader_cache *)g_shader_storage.data, (long)g_509444, 16, 0, g_43f408[45]);
    vertex_shader_apply(g_shader_storage.data);
}
