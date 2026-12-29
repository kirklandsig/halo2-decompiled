// @flags /O2 /arch:SSE /Gr
// Draws the motion sensor. The blips go into a small image of 64 by 64 pixels, the pulse and the mask are
// drawn over them, and the finished image is drawn on the screen. The pulse is an image that grows from
// the center every 2.1 seconds.
// motion_sensor_render in radar_blips.cpp calls motion_sensor_begin_blips, then draws each blip and ends
// with motion_sensor_finish_and_composite.
#include "bitmap_sequences.h"
#include "interface_bitmap_quad.h"
#include "shader_cache_block.h"
#include "render_state_cache.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include "hud_marker.h"
#include "sampler_state.h"
#include "render_device.h"
#include "render_mode_pass.h"
#include "render_filters_and_visibility.h"
#include "new_hud_state_and_layouts.h"
#include "layout_checks.h"
#include "render_targets.h"
#include "render_globals_definition.h"
#include "depth_of_field_layers.h"
#include "pixel_shader_words.h"
#include "render_depth_state.h"

/* Indices into the globals tag's interface tag list (interface.cpp). */
enum
{
	_interface_tag_motion_sensor_pulse = 7,
	_interface_tag_motion_sensor_mask = 8,
	_interface_tag_motion_sensor_blip = 12,
	_interface_tag_motion_sensor_pulsing_blip = 13
};

enum
{
	_vertex_register_texcoord = 1,
	_vertex_register_color = 5,

	/* Black with alpha 0x46, which stands outside the pulse's image. The alpha scales the blips underneath. */
	k_pulse_border_color = 0x46000000
};

#define k_motion_sensor_target_size 64.f
#define k_motion_sensor_split_screen_half_size 32.f
#define k_motion_sensor_full_screen_half_size 42.f

// Texture requests use a second view of the same bitmap element.
struct s_bitmap_view;
void combiner_program_set(D3DPIXELSHADERDEF const *program);
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;

/* True if the bitmaps of the blips were loaded when the image was started. Without them the sensor is not drawn. */
byte g_motion_sensor_blips_ready;

#include "texture_stage_storage.h"
#include "texture_stage_dimensions.h"
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
extern long g_render_player_view_count;

/* Gets one of the interface tags from the globals tag (interface.cpp). */
long interface_globals_tag_at(short index);

/* Returns the first image of a bitmap tag, or null if the tag has none. */
PRIVATE __forceinline s_bitmap_element *bitmap_tag_get_first_bitmap(long tag_index)
{
	s_bitmap_tag *blip_bitmap_tag = g_tag_instances[tag_index & k_tag_index_mask].bitmap;
	s_bitmap_element *first_bitmap = NULL;
	if (blip_bitmap_tag && blip_bitmap_tag->bitmap_count > 0)
	{
		first_bitmap = blip_bitmap_tag->bitmaps;
	}
	return first_bitmap;
}

/* Sets the color of the vertices that follow, opaque and with each component multiplied by scale. */
PRIVATE __forceinline void vertex_color_set_scaled(real scale, color3f const *color)
{
	real scaled_blue = color->blue * scale;
	real scaled_green = color->green * scale;
	real scaled_red = color->red * scale;
	D3DDevice_SetVertexData4f(_vertex_register_color, scaled_red, scaled_green, scaled_blue, 1.f);
}

#include "frame_storage.h"
#include "shader_input_state.h"

#include <stddef.h>

/* The pixel shader definition by the address of its first field. Written this way to match the original's
   code. */
CHECK_OFFSET(D3DPIXELSHADERDEF, PSAlphaInputs, 0);
#define motion_sensor_blip_shader_base (&g_render_pixel_shader_definition.PSAlphaInputs)

__declspec(noinline) void motion_sensor_begin_blips(void);

// Starts the image of the sensor: clears its render target and sets the states for the blips, whose colors
// add up. If a bitmap of the blips is not loaded yet, g_motion_sensor_blips_ready stays false and nothing is
// drawn.
// @retail 0x254200
void motion_sensor_begin_blips(void)
{
	s_bitmap_element *steady_blip_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_blip));
	s_bitmap_element *pulsing_blip_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulsing_blip));
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	g_motion_sensor_blips_ready = false;
	// The sensor starts blank once both blip textures are ready.
	if (bitmap_request_texture((s_bitmap_view *)steady_blip_bitmap, 0.0f) &&
		bitmap_request_texture((s_bitmap_view *)pulsing_blip_bitmap, 0.0f))
	{
		g_motion_sensor_blips_ready = true;
		surface_select_with_viewport(_render_target_radar, 0, false);
		if (g_frame_storage.scaled && !g_render_main_target_index)
			render_target_clear_full_screen();
		D3DDevice::Clear(0, 0, k_device_clear_color, 0, 1.0f, 0);
		render_depth_planes_apply(0.0f, 0.0f);
		texture_stage_bind_bitmap(0, steady_blip_bitmap, 0.0f);
		sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
		sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
		sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
		sampler_clear_adjustments(0);
		g_render_state_cache[_render_state_cull_mode] = D3DCULL_CCW;
		D3DDevice::SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
		// Overlapping blips add their colors without changing alpha.
		g_render_state_cache[_render_state_color_write_mask] = k_color_write_rgb;
		D3DDevice::SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
		g_render_state_cache[_render_state_alpha_blend_enabled] = TRUE;
		D3DDevice::SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		g_render_state_cache[_render_state_source_blend] = D3DBLEND_ONE;
		D3DDevice::SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		g_render_state_cache[_render_state_destination_blend] = D3DBLEND_ONE;
		D3DDevice::SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		g_render_state_cache[_render_state_blend_operation] = D3DBLENDOP_ADD;
		D3DDevice::SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		g_render_state_cache[_render_state_alpha_test_enabled] = FALSE;
		D3DDevice::SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		g_render_state_depth_function = D3DCMP_ALWAYS;
		D3DDevice::SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
		g_render_state_cache[_render_state_depth_bias] = 0;
		D3DDevice::SetRenderState(D3DRS_ZBIAS, 0);
		// The shader tints each blip with its vertex color.
		vertex_shader_select_global(_global_vertex_shader_screen_filter);
		vertex_shader_apply(g_shader_cache.binding_cache);
		memset((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_vertex_color, 0, 0);
		combiner_program_set((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base);
	}
}

#undef motion_sensor_blip_shader_base

// Draws one blip as a square centered on point in the sensor image. Its sides are four times size.
// brightness scales the three color components. A pulsing blip has a bitmap of its own. It is not the pulse,
// the growing image that motion_sensor_finish_and_composite draws over all blips.
// @retail 0x254490
void __stdcall motion_sensor_draw_blip_quad(point2f const *point, real brightness, real size, color3f const *color,
	bool is_pulsing_blip)
{
	s_bitmap_element *steady_blip_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_blip));
	s_bitmap_element *pulsing_blip_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulsing_blip));
	if (bitmap_request_texture((s_bitmap_view *)steady_blip_bitmap, 0.f) &&
		bitmap_request_texture((s_bitmap_view *)pulsing_blip_bitmap, 0.f))
	{
		s_bitmap_element *bitmap = is_pulsing_blip ? pulsing_blip_bitmap : steady_blip_bitmap;
		if (bitmap)
		{
			g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] =
				bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.f);
			// The second pointer to the bitmap stands to match the original's code.
			s_bitmap_element *image = bitmap;
			long bitmap_height = image->height;
			long bitmap_width = image->width;
			g_texture_stage_dimensions.width[0] = bitmap_width;
			g_texture_stage_dimensions.height[0] = bitmap_height;
		}
		if (g_motion_sensor_blips_ready)
		{
			real half_side = size * 2.f;
			point2f center = *point;
			texture_stages_apply();
			vertex_shader_apply(g_shader_cache.binding_cache);
			device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			vertex_color_set_scaled(brightness, color);
			static short const uv[k_quad_corner_count][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[0][0], uv[0][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y + half_side, k_maximum_depth, k_maximum_depth);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[1][0], uv[1][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y + half_side, k_maximum_depth, k_maximum_depth);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[2][0], uv[2][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y - half_side, k_maximum_depth, k_maximum_depth);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[3][0], uv[3][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y - half_side, k_maximum_depth, k_maximum_depth);
			D3DDevice_End();
		}
	}
}

// Draws the pulse and mask over the blips, then draws the finished sensor image on the screen at center
// with HUD opacity. The pulse takes the player's marker color. Increasing pulse_scale shrinks the pulse.
// The image is smaller when several views share the screen.
// @retail 0x2548f0
void __stdcall motion_sensor_finish_and_composite(point2f const *center, real pulse_scale)
{
	s_bitmap_element *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulse));
	s_bitmap_element *mask_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_mask));
	if (g_motion_sensor_blips_ready)
	{
		if (bitmap_request_texture((s_bitmap_view *)pulse_bitmap, 0.f) &&
			bitmap_request_texture((s_bitmap_view *)mask_bitmap, 0.f))
		{
			// Draw the pulse over the blips in the player's marker color. The alpha of its image scales the
			// blips underneath. Outside the image the border color is black with alpha 0x46, so the blips
			// keep 0x46 / 0xff of their brightness there.
			device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
			device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
			device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
			device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			texture_stage_bind_bitmap(0, pulse_bitmap, 0.f);
			sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
			sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
			sampler_state_write(0, D3DTSS_BORDERCOLOR, k_pulse_border_color);
			sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
			sampler_clear_adjustments(0);
			device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
			vertex_shader_select_global(_global_vertex_shader_screen_filter);
			vertex_shader_apply(g_shader_cache.binding_cache);
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			// The pulse image times the vertex color, for color and alpha alike
			g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSRGBInputs[0] =
				PS_COMBINERINPUTS(_combiner_texture0, _combiner_vertex_color, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
				_combiner_texture0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
			combiner_program_set(&g_render_pixel_shader_definition);
			color3f const *color = &player_get_marker_color(g_render_view_storage.view_context.local_user)->rgb;
			texture_stages_apply();
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData4f(_vertex_register_color, color->red, color->green, color->blue, 1.f);
			static point2f const corners[k_quad_corner_count] =
			{
				{ 0.f, 0.f },
				{ k_motion_sensor_target_size, 0.f },
				{ k_motion_sensor_target_size, k_motion_sensor_target_size },
				{ 0.f, k_motion_sensor_target_size }
			};
			D3DDevice::SetVertexData2f(_vertex_register_texcoord, pulse_scale * 0.5f + 0.5f, 0.5f - pulse_scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, k_maximum_depth, k_maximum_depth);
			D3DDevice::SetVertexData2f(_vertex_register_texcoord, 0.5f - pulse_scale * 0.5f, 0.5f - pulse_scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, k_maximum_depth, k_maximum_depth);
			// The inline_depth lines select which device calls are expanded in place, to match the original's
			// code.
			#pragma inline_depth(0)
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.5f - pulse_scale * 0.5f, pulse_scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, pulse_scale * 0.5f + 0.5f, pulse_scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_End();

			// Multiply the sensor image by the mask's alpha. The shader takes just the mask image, so the
			// vertex color below has no effect.
			texture_stage_bind_bitmap(0, mask_bitmap, 0.f);
			device_state_write_cached(D3DRS_SRCBLEND, k_blend_factor_zero);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
#pragma inline_depth()
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_texture0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
			combiner_program_set(&g_render_pixel_shader_definition);
			texture_stages_apply();
			#pragma inline_depth(0)
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData4f(_vertex_register_color, 0.4f, 0.8f, 0.4f, 1.f);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 1.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 1.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, k_maximum_depth, k_maximum_depth);
			D3DDevice_End();

			// Composite the finished sensor image onto the screen with HUD opacity.
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			texture_stage_bind_render_target(0, _render_target_radar);
			texture_stage_state_write_direct(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			texture_stage_state_write_direct(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
			texture_stage_state_write_direct(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			texture_stage_state_write_direct(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			texture_stage_state_write_direct(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
			#pragma inline_depth()
			D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
			#pragma inline_depth(0)
			texture_stage_state_write_direct(0, D3DTSS_MAXANISOTROPY, 0);
			texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
			texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
			texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
			texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
			device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
			byte opacity = (byte)(long)(new_hud_get_opacity(g_render_view_storage.view_context.local_user) * 255.f);
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			g_render_pixel_shader_definition.PSConstant0[0] = D3DCOLOR_ARGB(opacity, opacity, opacity, opacity);
			// The sensor image times the opacity in constant 0. The product replaces the texture's register.
			g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSRGBInputs[0] =
				PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0, 0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_texture0);
			g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
				_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_texture0);
			g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0xff00ff00; // The final stage does not read it.
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_texture0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
			combiner_program_set(&g_render_pixel_shader_definition);
			real half_size = g_render_player_view_count > 1 ?
				k_motion_sensor_split_screen_half_size : k_motion_sensor_full_screen_half_size;
			real const *point_x = &center->x;
			real const *point_y = &center->y;
			texture_stages_apply();
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 0, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y - half_size, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 1, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y - half_size, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 1, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y + half_size, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 0, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y + half_size, k_maximum_depth, k_maximum_depth);
			D3DDevice_End();
			#pragma inline_depth(255)
		}
		else if (g_motion_sensor_blips_ready) // tested again to match the original's code
		{
			// Restore the main render target when the pulse or mask texture is not ready.
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		}
	}
}
