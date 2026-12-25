// @flags /O2 /arch:SSE /Gr
// Draws the motion sensor. The blips go into a small image of 64 by 64 pixels, the pulse and the mask are
// drawn over them, and the finished image is drawn on the screen.
#include "bitmap_sequences.h"
#include "shader_storage.h"
#include "render_state_cache.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include "map_marker_lists.h"
#include "sampler_state.h"
#include "render_device.h"
#include "selected_source_pass.h"
#include "render_filters_and_visibility.h"
#include "new_hud_state_and_layouts.h"
#include "layout_checks.h"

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
	_render_target_radar = 0x1d,
	_global_vertex_shader_screen_quad = 12,
	_vertex_register_texcoord = 1,
	_vertex_register_color = 5,
	k_quad_corner_count = 4,
	k_clear_color_target = 0xf0,
	k_color_write_rgb = 0x10101,
	_cull_mode_none = 0,
	_blend_factor_zero = 0,
	k_pulse_border_color = 0x46000000
};

#define k_depth_buffer_maximum 16777215.f
#define k_motion_sensor_target_size 64.f
#define k_motion_sensor_split_screen_half_size 32.f
#define k_motion_sensor_full_screen_half_size 42.f

struct s_bitmap_view;
void combiner_program_set(D3DPIXELSHADERDEF const *program);
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
#if !GAME_BUILD // On PC, render_state_cache.h maps the depth function to a table entry.
extern dword g_render_state_depth_function;

#endif

/* True if the bitmaps of the blips were loaded when the image was started; else the sensor is not drawn. */
byte g_motion_sensor_blips_ready;

#include "texture_stage_storage.h"
#include "texture_stage_dimensions.h"
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
extern long g_render_player_view_count;

/* Gets one of the interface tags from the globals tag (interface.cpp). */
long interface_globals_tag_at(short index);

PRIVATE __forceinline s_bitmap_view *bitmap_tag_get_first_bitmap(long tag_index)
{
	s_bitmap_tag *bitmap_group = g_tag_instances[tag_index & 0xffff].group;
	s_bitmap_view *first_bitmap = NULL;
	if (bitmap_group && bitmap_group->bitmap_count > 0)
	{
		first_bitmap = (s_bitmap_view *)bitmap_group->bitmaps;
	}
	return first_bitmap;
}

PRIVATE __forceinline void vertex_color_set_scaled(real scale, color3f const *color)
{
	real scaled_blue = color->blue * scale;
	real scaled_green = color->green * scale;
	real scaled_red = color->red * scale;
	D3DDevice_SetVertexData4f(_vertex_register_color, scaled_red, scaled_green, scaled_blue, 1.f);
}

#include "frame_storage.h"
#include "reset_storage.h"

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
	s_bitmap_view *normal_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_blip));
	s_bitmap_view *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulsing_blip));
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_reset_storage.data);
	g_motion_sensor_blips_ready = false;
	if (bitmap_request_texture(normal_bitmap, 0.0f) && bitmap_request_texture(pulse_bitmap, 0.0f))
	{
		g_motion_sensor_blips_ready = true;
		surface_select_with_viewport(_render_target_radar, 0, false);
		if (g_frame_storage.scaled && !g_render_main_target_index)
			render_target_clear_full_screen();
		D3DDevice::Clear(0, 0, k_clear_color_target, 0, 1.0f, 0);
		render_depth_planes_apply(0.0f, 0.0f);
		texture_stage_bind_bitmap(0, (s_bitmap_element *)normal_bitmap, 0.0f);
		sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
		sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
		sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
		sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(0, D3DTSS_COLORSIGN, 0);
		sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
		g_render_state_cache[_render_state_cull_mode] = D3DCULL_CCW;
		D3DDevice::SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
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
		vertex_shader_select_global(_global_vertex_shader_screen_quad);
		vertex_shader_apply(g_shader_storage.binding_cache);
		memset((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = 1;
		g_render_pixel_shader_definition.PSCombinerCount = 1;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8040000;
		combiner_program_set((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base);
	}
}

#undef motion_sensor_blip_shader_base

// Draws one blip as a square around a point of the sensor's image. scale dims the color, the square's sides
// are four times size long, and pulse selects the bitmap of a blip that pulses.
// @retail 0x254490
void __stdcall motion_sensor_draw_blip_quad(point2f const *point, real scale, real size, color3f const *color, bool pulse)
{
	s_bitmap_view *normal_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_blip));
	s_bitmap_view *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulsing_blip));
	if (bitmap_request_texture(normal_bitmap, 0.f) && bitmap_request_texture(pulse_bitmap, 0.f))
	{
		s_bitmap_view *bitmap = pulse ? pulse_bitmap : normal_bitmap;
		if (bitmap)
		{
			g_texture_stage_storage.textures[1][0] = bitmap_get_texture_wait(bitmap, 0.f);
			s_bitmap_element *image = (s_bitmap_element *)bitmap;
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
			vertex_shader_apply(g_shader_storage.binding_cache);
			device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			vertex_color_set_scaled(scale, color);
			static short const uv[k_quad_corner_count][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[0][0], uv[0][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y + half_side, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[1][0], uv[1][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y + half_side, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[2][0], uv[2][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y - half_side, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice::SetVertexData2s(_vertex_register_texcoord, uv[3][0], uv[3][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y - half_side, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_End();
		}
	}
}

// Draws the pulse, in the player's marker color, and the mask over the blips, then the finished image on the
// screen around center, with the opacity of the HUD. A larger scale makes the pulse smaller. The image is 84
// pixels wide on the screen, or 64 when the screen is split.
// @retail 0x2548f0
void __stdcall motion_sensor_finish_and_composite(point2f const *center, real scale)
{
	s_bitmap_view *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_pulse));
	s_bitmap_view *mask_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(_interface_tag_motion_sensor_mask));
	if (g_motion_sensor_blips_ready)
	{
		if (bitmap_request_texture(pulse_bitmap, 0.f) && bitmap_request_texture(mask_bitmap, 0.f))
		{
			// Draw the pulse over the blips in the player's marker color.
			device_state_write_cached(D3DRS_CULLMODE, D3DCULL_CCW);
			device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
			device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
			device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			texture_stage_bind_bitmap(0, (s_bitmap_element *)pulse_bitmap, 0.f);
			sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
			sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
			sampler_state_write(0, D3DTSS_BORDERCOLOR, k_pulse_border_color);
			sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
			sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
			sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
			sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
			sampler_state_write(0, D3DTSS_COLORSIGN, 0);
			sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
			device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
			vertex_shader_select_global(_global_vertex_shader_screen_quad);
			vertex_shader_apply(g_shader_storage.binding_cache);
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			g_render_pixel_shader_definition.PSTextureModes = 1;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8040000;
			g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
			g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
			combiner_program_set(&g_render_pixel_shader_definition);
			color3f const *color = (color3f const *)player_get_marker_color(g_render_view_storage.view_context.local_user);
			texture_stages_apply();
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData4f(_vertex_register_color, color->red, color->green, color->blue, 1.f);
			static point2f const corners[k_quad_corner_count] = { { 0.f, 0.f }, { k_motion_sensor_target_size, 0.f }, { k_motion_sensor_target_size, k_motion_sensor_target_size }, { 0.f, k_motion_sensor_target_size } };
			D3DDevice::SetVertexData2f(_vertex_register_texcoord, scale * 0.5f + 0.5f, 0.5f - scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice::SetVertexData2f(_vertex_register_texcoord, 0.5f - scale * 0.5f, 0.5f - scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			// The inline_depth lines select which device calls are expanded in place, to match the original's
			// code.
			#pragma inline_depth(0)
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.5f - scale * 0.5f, scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, scale * 0.5f + 0.5f, scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_End();

			// Multiply the sensor image by the mask's alpha.
			texture_stage_bind_bitmap(0, (s_bitmap_element *)mask_bitmap, 0.f);
			device_state_write_cached(D3DRS_SRCBLEND, _blend_factor_zero);
			device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
#pragma inline_depth()
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			g_render_pixel_shader_definition.PSTextureModes = 1;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
			combiner_program_set(&g_render_pixel_shader_definition);
			texture_stages_apply();
			#pragma inline_depth(0)
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData4f(_vertex_register_color, 0.4f, 0.8f, 0.4f, 1.f);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 1.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 0.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2f(_vertex_register_texcoord, 1.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, k_depth_buffer_maximum, k_depth_buffer_maximum);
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
			g_render_pixel_shader_definition.PSTextureModes = 1;
			g_render_pixel_shader_definition.PSCombinerCount = 1;
			g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8010000;
			g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x80;
			g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18110000;
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x80;
			g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0xff00ff00;
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
			combiner_program_set(&g_render_pixel_shader_definition);
			real half_size = g_render_player_view_count > 1 ? k_motion_sensor_split_screen_half_size : k_motion_sensor_full_screen_half_size;
			real const *point_x = &center->x;
			real const *point_y = &center->y;
			texture_stages_apply();
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 0, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y - half_size, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 1, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y - half_size, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 1, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y + half_size, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_SetVertexData2s(_vertex_register_texcoord, 0, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y + half_size, k_depth_buffer_maximum, k_depth_buffer_maximum);
			D3DDevice_End();
			#pragma inline_depth(255)
		}
		else if (g_motion_sensor_blips_ready)
		{
			// Restore the main render target when the pulse or mask texture is not ready.
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		}
	}
}
