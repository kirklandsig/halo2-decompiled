// @flags /O2 /Gr /arch:SSE
/* Sets up the graphics device for each of the seven decal layers. The layers before and after lighting
   share a blend mode. The test layer draws solid red with depth testing disabled.
   The PC build also initializes the shader cache here at startup. */

#include "base_definitions.h"
#include "render_globals_definition.h"
#include "shader_input_state.h"
#include "shader_cache_block.h"
#include <xtl.h>
#include "sampler_state.h"
#include <string.h>
#include "decal_render_state.h"
#include "decal_records.h"
#include "vertex_inputs.h"
#include "render_state_cache.h"
#include "render_visibility_lists.h"
#include "render_device.h"
#include "selected_source_pass.h"
#include "render_filters_and_visibility.h"
#include "bitmap_tag_lookups.h"
#include "layout_checks.h"

#if GAME_BUILD
#include <new.h>
#include "shader_cache.h"

// The start-up code of the original builds the shader cache in place. The PC version does it here, as nothing
// later would.
CHECK_SIZE(s_shader_cache, sizeof(g_shader_cache.binding_cache));

struct c_shader_cache_initializer
{
	c_shader_cache_initializer() { ::new (g_shader_cache.binding_cache) s_shader_cache; }
};

static c_shader_cache_initializer g_shader_cache_initializer;
#endif

// A color combiner is a pixel shader stage that multiplies two pairs of inputs and can add
// the products. The second stage blends the bitmap with one of these constant inputs.
// See pixel_shader_words.h for the registers and the layout of the packed shader words.
enum { k_decal_combiner_half_gray = 0xa0, k_decal_combiner_white = 0x20 };

#define k_decal_depth_offset -200.0f

struct s_render_reset_state;
extern long g_decal_current_bitmap_index, g_decal_current_bitmap_tag_index, g_decal_current_layer;
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern D3DResource *g_decal_vertex_buffer;
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);

// Sets the texture, depth, blend and shader states that the decals of one layer (e_decal_layer) are drawn with.
// @retail 0x43a40
void __stdcall decal_layer_set_render_state(long layer)
{
	g_decal_current_layer = layer;
	g_decal_current_bitmap_tag_index = NONE;
	g_decal_current_bitmap_index = 0;
	*(dword *)g_decal_current_color = 0;  // All four packed color bytes clear together.
	g_decal_color_pending = true;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_shader_input_state.data);
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	// Start with the default bitmap until a decal supplies its own.
	long tag = render_globals_get()->default_bitmap.tag_index;
	if (tag != NONE)
	{
		s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, 1);
		if (bitmap)
			texture_stage_bind_bitmap(0, bitmap, 0.0f);
	}
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	// Only the test layer ignores the depth of other surfaces.
	if (layer != _decal_layer_test)
	{
		device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
		device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
		device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
		device_state_write_cached(D3DRS_ZBIAS, 0);
	}
	else
	{
		device_state_write_cached(D3DRS_CULLMODE, 0);
		device_state_write_cached(D3DRS_ZENABLE, 0);
#pragma inline_depth(0)
		device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
		device_state_write_cached(D3DRS_ZWRITEENABLE, 1);
#pragma inline_depth(255)
		device_state_write_cached(D3DRS_ZBIAS, 0);
	}
	switch (layer)
	{
	case _decal_layer_before_lights:
	case _decal_layer_after_lights:
		// The bitmap times the color of the decal, over the picture by the alpha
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
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		break;
	case _decal_layer_double_multiply:
	case _decal_layer_multiply:
		// Multiply the source and target colors. Double multiply adds the same product a second time.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = 1;
		g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
		g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
		// As alpha falls to zero, the bitmap fades toward white for multiply and half gray
		// for double multiply. Either way, the target color is unchanged at zero alpha.
		g_render_pixel_shader_definition.PSRGBInputs[1] = ((layer == _decal_layer_double_multiply ?
			k_decal_combiner_half_gray : k_decal_combiner_white) << 8) | 0x81c003c;
		g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
		pixel_shader_apply(&g_render_pixel_shader_definition);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_target_color);
		device_state_write_cached(D3DRS_DESTBLEND, layer == _decal_layer_double_multiply ?
			k_blend_factor_source_color : k_blend_factor_zero);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		break;
	case _decal_layer_maximum:
		// The bitmap times the color, times the alpha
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
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_BLENDOP, k_blend_operation_maximum);
		break;
	case _decal_layer_inverse_alpha:
		// The bitmap times the color and the alpha, over the picture by one minus the alpha of the bitmap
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
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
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
	if (layer != _decal_layer_test)
	{
		// The offset moves the decals toward the viewer, off the surfaces they lie on.
		// The device takes the bits of each real as a dword.
		device_state_write_cached(D3DRS_SOLIDOFFSETENABLE, 1);
		real offset = k_decal_depth_offset;
		device_state_write_cached(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&offset);
		real slope = 0.0f;
		device_state_write_cached(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&slope);
	}
	else
	{
		device_state_write_cached(D3DRS_SOLIDOFFSETENABLE, 0);
	}
	// All layers draw from the same decal vertex buffer.
	vertex_shader_select_global(_global_vertex_shader_decal);
	vertex_stream_add((s_shader_cache *)g_shader_cache.binding_cache, (long)g_decal_vertex_buffer,
		sizeof(s_decal_quad_vertex), 0, g_vertex_stream_descriptor_table[_vertex_layout_decal]);
	vertex_shader_apply(g_shader_cache.binding_cache);
}
