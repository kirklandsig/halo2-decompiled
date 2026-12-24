// @flags /O2 /arch:SSE /Gr
// Draws the motion sensor. The blips go into a small image of 64 by 64 pixels, the pulse and the mask are
// drawn over them, and the finished image is drawn on the screen.
#include "shader_storage.h"
#include "render_state_cache.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include "map_marker_lists.h"
#include "sampler_state.h"

struct s_bitmap_view;
struct s_bitmap_element;
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority);
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);
void surface_select_with_viewport(short index, short element, bool use_depth);
dword vertex_shader_select_global(long index);
void __stdcall vertex_shader_apply(void *memory);
void combiner_program_set(D3DPIXELSHADERDEF const *program);
extern long g_render_main_target_index;
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
#if !GAME_BUILD // in the PC version render_state_cache.h makes these entries of its table
extern dword g_render_state_depth_function;

#endif

/* True if the bitmaps of the blips were loaded when the image was started; else the sensor is not drawn. */
byte g_motion_sensor_blips_ready;

#include "texture_stage_storage.h"
#include "texture_stage_dimensions.h"
D3DTexture *bitmap_get_texture_wait(s_bitmap_view *bitmap, real priority);
void texture_stages_apply(void);
void texture_stage_bind_render_target(short stage, short index);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
real new_hud_get_opacity(long user_index);
extern long g_render_player_view_count;

/* Gets one of the interface tags that the globals list (interface.cpp). The motion sensor uses 7 for the
   pulse, 8 for the mask, 12 for a normal blip and 13 for a blip that pulses. */
long interface_globals_tag_at(short index);

PRIVATE __forceinline s_bitmap_view *bitmap_tag_get_first_bitmap(long tag_index)
{
	byte *bitmap_group = g_tag_instances[tag_index & 0xffff].bytes;
	s_bitmap_view *first_bitmap = NULL;
	if (bitmap_group && *(long *)(bitmap_group + 0x44) > 0)
	{
		first_bitmap = *(s_bitmap_view **)(bitmap_group + 0x48);
	}
	return first_bitmap;
}

PRIVATE __forceinline void vertex_color_set_scaled(real scale, color3f const *color)
{
	real scaled_blue = color->blue * scale;
	real scaled_green = color->green * scale;
	real scaled_red = color->red * scale;
	D3DDevice_SetVertexData4f(5, scaled_red, scaled_green, scaled_blue, 1.f);
}

#include "frame_storage.h"
#include "reset_storage.h"
extern byte g_render_shader_state_dirty;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
void render_target_clear_full_screen(void);
void __stdcall render_depth_planes_apply(real x, real y);

#include <stddef.h>

/* The pixel shader definition by the address of its first field. Written this way to match the original's
   code. */
typedef char assert_254200_offset[(offsetof(D3DPIXELSHADERDEF, PSAlphaInputs) == 0) ? 1 : -1];
#define motion_sensor_blip_shader_base (&g_render_pixel_shader_definition.PSAlphaInputs)

__declspec(noinline) void motion_sensor_begin_blips(void);

// Starts the image of the sensor: clears its render target and sets the states for the blips, whose colors
// add up. If a bitmap of the blips is not loaded yet, g_motion_sensor_blips_ready stays false and nothing is
// drawn.
// @retail 0x254200
void motion_sensor_begin_blips(void)
{
    s_bitmap_view *first = bitmap_tag_get_first_bitmap(interface_globals_tag_at(12));
    s_bitmap_view *second = bitmap_tag_get_first_bitmap(interface_globals_tag_at(13));
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    g_motion_sensor_blips_ready = false;
    if (bitmap_request_texture(first, 0.0f) && bitmap_request_texture(second, 0.0f))
    {
        g_motion_sensor_blips_ready = true;
        surface_select_with_viewport(0x1d, 0, false);
        if (g_frame_storage.scaled && !g_render_main_target_index)
            render_target_clear_full_screen();
        D3DDevice::Clear(0, 0, 0xf0, 0, 1.0f, 0);
        render_depth_planes_apply(0.0f, 0.0f);
        texture_stage_bind_bitmap(0, (s_bitmap_element *)first, 0.0f);
        sampler_state_write(0, D3DTSS_ADDRESSU, 4);
        sampler_state_write(0, D3DTSS_ADDRESSV, 4);
        sampler_state_write(0, D3DTSS_MAGFILTER, 2);
        sampler_state_write(0, D3DTSS_MINFILTER, 2);
        sampler_state_write(0, D3DTSS_MIPFILTER, 1);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        g_render_state_cache[_render_state_cull_mode] = 0x901;
        D3DDevice::SetRenderState(D3DRS_CULLMODE, 0x901);
        g_render_state_cache[_render_state_color_write_mask] = 0x10101;
        D3DDevice::SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
        g_render_state_cache[_render_state_alpha_blend_enabled] = 1;
        D3DDevice::SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
        g_render_state_cache[_render_state_source_blend] = 1;
        D3DDevice::SetRenderState(D3DRS_SRCBLEND, 1);
        g_render_state_cache[_render_state_destination_blend] = 1;
        D3DDevice::SetRenderState(D3DRS_DESTBLEND, 1);
        g_render_state_cache[_render_state_blend_operation] = 0x8006;
        D3DDevice::SetRenderState(D3DRS_BLENDOP, 0x8006);
        g_render_state_cache[_render_state_alpha_test_enabled] = 0;
        D3DDevice::SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        g_render_state_depth_function = 0x207;
        D3DDevice::SetRenderState(D3DRS_ZFUNC, 0x207);
        g_render_state_cache[_render_state_depth_bias] = 0;
        D3DDevice::SetRenderState(D3DRS_ZBIAS, 0);
        vertex_shader_select_global(12);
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
	s_bitmap_view *normal_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(12));
	s_bitmap_view *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(13));
	if (bitmap_request_texture(normal_bitmap, 0.f) && bitmap_request_texture(pulse_bitmap, 0.f))
	{
		s_bitmap_view *bitmap = pulse ? pulse_bitmap : normal_bitmap;
		if (bitmap)
		{
			g_texture_stage_storage.textures[1][0] = bitmap_get_texture_wait(bitmap, 0.f);
			long bitmap_height = *(short *)((byte *)bitmap + 6);
			long bitmap_width = *(short *)((byte *)bitmap + 4);
			g_texture_stage_dimensions.width[0] = bitmap_width;
			g_texture_stage_dimensions.height[0] = bitmap_height;
		}
		if (g_motion_sensor_blips_ready)
		{
			real half_side = size * 2.f;
			point2f center = *point;
			texture_stages_apply();
			vertex_shader_apply(g_shader_storage.binding_cache);
			device_state_write_cached(D3DRS_CULLMODE, 0);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			vertex_color_set_scaled(scale, color);
			static short const uv[4][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
			D3DDevice::SetVertexData2s(1, uv[0][0], uv[0][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y + half_side, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[1][0], uv[1][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y + half_side, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[2][0], uv[2][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x + half_side, center.y - half_side, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[3][0], uv[3][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, center.x - half_side, center.y - half_side, 16777215.f, 16777215.f);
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
	s_bitmap_view *pulse_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(7));
	s_bitmap_view *mask_bitmap = bitmap_tag_get_first_bitmap(interface_globals_tag_at(8));
	if (g_motion_sensor_blips_ready)
	{
		if (bitmap_request_texture(pulse_bitmap, 0.f) && bitmap_request_texture(mask_bitmap, 0.f))
		{
			device_state_write_cached(D3DRS_CULLMODE, 0x901);
			device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
			device_state_write_cached(D3DRS_BLENDOP, 0x8006);
			device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
			device_state_write_cached(D3DRS_ZFUNC, 0x207);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			texture_stage_bind_bitmap(0, (s_bitmap_element *)pulse_bitmap, 0.f);
			sampler_state_write(0, D3DTSS_ADDRESSU, 4);
			sampler_state_write(0, D3DTSS_ADDRESSV, 4);
			sampler_state_write(0, D3DTSS_BORDERCOLOR, 0x46000000);
			sampler_state_write(0, D3DTSS_MAGFILTER, 2);
			sampler_state_write(0, D3DTSS_MINFILTER, 2);
			sampler_state_write(0, D3DTSS_MIPFILTER, 1);
			sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
			sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
			sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
			sampler_state_write(0, D3DTSS_COLORSIGN, 0);
			sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
			device_state_write_cached(D3DRS_SRCBLEND, 1);
			device_state_write_cached(D3DRS_DESTBLEND, 0x302);
			vertex_shader_select_global(0xc);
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
			D3DDevice_SetVertexData4f(5, color->red, color->green, color->blue, 1.f);
			static point2f const corners[4] = { { 0.f, 0.f }, { 64.f, 0.f }, { 64.f, 64.f }, { 0.f, 64.f } };
			D3DDevice::SetVertexData2f(1, scale * 0.5f + 0.5f, 0.5f - scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2f(1, 0.5f - scale * 0.5f, 0.5f - scale * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, 16777215.f, 16777215.f);
			// The inline_depth lines select which device calls are expanded in place, to match the original's
			// code.
			#pragma inline_depth(0)
			D3DDevice_SetVertexData2f(1, 0.5f - scale * 0.5f, scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2f(1, scale * 0.5f + 0.5f, scale * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, 16777215.f, 16777215.f);
			D3DDevice_End();

			// The mask's alpha dims what is drawn so far.
			texture_stage_bind_bitmap(0, (s_bitmap_element *)mask_bitmap, 0.f);
			device_state_write_cached(D3DRS_SRCBLEND, 0);
			device_state_write_cached(D3DRS_DESTBLEND, 0x302);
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
			D3DDevice_SetVertexData4f(5, 0.4f, 0.8f, 0.4f, 1.f);
			D3DDevice_SetVertexData2f(1, 1.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2f(1, 0.f, 0.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2f(1, 0.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2f(1, 1.f, 1.f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, 16777215.f, 16777215.f);
			D3DDevice_End();

			// The finished image is drawn on the screen.
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			texture_stage_bind_render_target(0, 0x1d);
			texture_stage_state_write_direct(0, D3DTSS_ADDRESSU, 3);
			texture_stage_state_write_direct(0, D3DTSS_ADDRESSV, 3);
			texture_stage_state_write_direct(0, D3DTSS_MAGFILTER, 2);
			texture_stage_state_write_direct(0, D3DTSS_MINFILTER, 2);
			texture_stage_state_write_direct(0, D3DTSS_MIPFILTER, 1);
			#pragma inline_depth()
			D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
			#pragma inline_depth(0)
			texture_stage_state_write_direct(0, D3DTSS_MAXANISOTROPY, 0);
			texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
			texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
			texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
			texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
			device_state_write_cached(D3DRS_SRCBLEND, 1);
			device_state_write_cached(D3DRS_DESTBLEND, 0x303);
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
			real half_size = g_render_player_view_count > 1 ? 32.f : 42.f;
			real const *point_x = &center->x;
			real const *point_y = &center->y;
			texture_stages_apply();
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2s(1, 0, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y - half_size, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 1, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y - half_size, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 1, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + half_size, *point_y + half_size, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 0, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - half_size, *point_y + half_size, 16777215.f, 16777215.f);
			D3DDevice_End();
			#pragma inline_depth(255)
		}
		else if (g_motion_sensor_blips_ready)
		{
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		}
	}
}
