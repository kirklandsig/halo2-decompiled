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
#include "pixel_shader_words.h"
#include "decal_records.h"
#include "vertex_inputs.h"
#include "render_state_cache.h"
#include "render_visibility_lists.h"
#include "render_device.h"
#include "selected_source_pass.h"
#include "render_filters_and_visibility.h"
#include "bitmap_tag_lookups.h"
#include "layout_checks.h"

#include <new.h>
#include "shader_cache.h"
#include "port_differences.h"

// The original's start-up code builds the shader cache in place.
CHECK_SIZE(s_shader_cache, sizeof(g_shader_cache.binding_cache));
PORT_ONLY(static s_shader_cache *const g_shader_cache_in_place = ::new (g_shader_cache.binding_cache) s_shader_cache;)

// A color combiner is a pixel shader stage that multiplies two pairs of inputs and can add
// the products. For the two multiply layers, the second stage blends the bitmap with
// white or half gray. See pixel_shader_words.h for the registers and the layout of the
// packed shader words.
enum
{
	k_decal_default_image_index = 1,
	k_decal_combiner_half_gray = _combiner_one_half,
	k_decal_combiner_white = _combiner_one,
	k_decal_blue = 0xff,
	k_decal_test_red = 0xff0000
};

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
	// Use the second image in the default bitmap tag until a decal supplies its own.
	long tag = render_globals_get()->default_bitmap.tag_index;
	if (tag != NONE)
	{
		s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, k_decal_default_image_index);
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
	// Only the test layer ignores the depth of other surfaces and shows both sides of a face.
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
		// The pragma keeps these two writes calls, as in the original's code.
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
		// Multiply the bitmap by the decal color, including alpha. Multiply the resulting
		// RGB by that alpha and the second vertex color's alpha. Only the first of
		// these two alpha factors determines how much of the picture underneath remains.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0, _combiner_vertex_color, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(
			_combiner_product_ef, _combiner_second_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(
			_combiner_temporary0, _combiner_temporary0 | k_combiner_alpha,
			_combiner_temporary0 | k_combiner_alpha, 0);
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
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 2 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		// As alpha falls to zero, the bitmap fades toward white for multiply and half gray
		// for double multiply. Either way, the target color is unchanged at zero alpha.
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
			_combiner_texture0, _combiner_temporary0 | k_combiner_alpha,
			layer == _decal_layer_double_multiply ? k_decal_combiner_half_gray : k_decal_combiner_white,
			_combiner_temporary0 | k_combiner_alpha | k_combiner_inverted);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(
			0, 0, 0, _combiner_temporary0);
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
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0, _combiner_vertex_color, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(
			_combiner_temporary0, _combiner_temporary0 | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
		pixel_shader_apply(&g_render_pixel_shader_definition);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_BLENDOP, k_blend_operation_maximum);
		break;
	case _decal_layer_inverse_alpha:
		// Multiply the bitmap color by the first vertex color, the first vertex alpha and
		// a scale. For opacity, multiply one minus the bitmap alpha by the first vertex
		// alpha and the blue component of the second vertex color. The second stage makes
		// the scale: a mix from the bitmap alpha to one, by the color of texture 3.
		// PSTextureModes turns on texture 0 alone, so texture 3 reads no image.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 2 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSConstant0[0] = k_decal_blue;
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0, _combiner_vertex_color, _combiner_second_vertex_color, _combiner_constant0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_temporary0) | _combiner_temporary1; // C * D goes to temporary 1.
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha | k_combiner_inverted, _combiner_vertex_color | k_combiner_alpha,
			0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_texture3 | k_combiner_inverted,
			_combiner_one, _combiner_texture3);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary1);
		g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_temporary1, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(
			_combiner_product_ef, _combiner_vertex_color | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(
			_combiner_temporary0, _combiner_temporary1, _combiner_temporary0 | k_combiner_alpha, 0);
		pixel_shader_apply(&g_render_pixel_shader_definition);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		break;
	default: // the test layer: solid red without blending
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = 0;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = k_decal_test_red;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(
			0, 0, 0, _combiner_constant0);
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
