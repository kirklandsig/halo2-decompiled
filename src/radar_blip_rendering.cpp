// @flags /O2 /arch:SSE /Gr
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
D3DTexture *bitmap_request_texture(s_bitmap_view *arg_0, real arg_1);
bool texture_stage_bind_bitmap(short arg_0, s_bitmap_element *arg_1, real arg_2);
void surface_select_with_viewport(short arg_0, short arg_1, bool arg_2);
dword vertex_shader_select_global(long arg_0);
void __stdcall vertex_shader_apply(void *arg_0);
void combiner_program_set(D3DPIXELSHADERDEF const *arg_0);
extern long g_render_main_target_index;
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
#if !GAME_BUILD // entries of the render state table in the whole game (render_state_cache.h)
extern dword g_render_state_cull_mode, g_render_state_color_write_mask, g_render_state_alpha_blend_enabled, g_render_state_source_blend, g_render_state_destination_blend;
extern dword g_render_state_blend_operation, g_render_state_alpha_test_enabled, g_render_state_depth_function, g_render_state_depth_bias;
#endif
byte g_motion_sensor_blips_ready;
#include "texture_stage_storage.h"
#include "texture_stage_dimensions.h"
D3DTexture *bitmap_get_texture_wait(s_bitmap_view *arg_0, real arg_1);
void texture_stages_apply(void);
void texture_stage_bind_render_target(short arg_0, short arg_1);
void device_state_write_cached(D3DRENDERSTATETYPE arg_0, dword arg_1);
void texture_stage_state_write_direct(dword arg_0, D3DTEXTURESTAGESTATETYPE arg_1, dword arg_2);
real new_hud_get_opacity(long arg_0);
extern long g_render_player_view_count;

/* the tag index of one of the global interface tag references (src/interface.cpp) */
long interface_globals_tag_at(short index);

PRIVATE __forceinline s_bitmap_view *bitmap_tag_get_first_bitmap(long arg_0)
{
	byte *local_0 = g_tag_instances[arg_0 & 0xffff].bytes;
	s_bitmap_view *local_1 = NULL;
	if (local_0 && *(long *)(local_0 + 0x44) > 0)
	{
		local_1 = *(s_bitmap_view **)(local_0 + 0x48);
	}
	return local_1;
}

PRIVATE __forceinline void vertex_color_set_scaled(real arg_0, color3f const *arg_1)
{
	real local_0 = arg_1->blue * arg_0;
	real local_1 = arg_1->green * arg_0;
	real local_2 = arg_1->red * arg_0;
	D3DDevice_SetVertexData4f(5, local_2, local_1, local_0, 1.f);
}

#include "frame_storage.h"
#include "reset_storage.h"
extern byte g_render_shader_state_dirty;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
void render_target_clear_full_screen(void);
void __stdcall render_depth_planes_apply(real x, real y);

#include <stddef.h>
typedef char assert_254200_offset[(offsetof(D3DPIXELSHADERDEF, PSAlphaInputs) == 0) ? 1 : -1];
#define motion_sensor_blip_shader_base (&g_render_pixel_shader_definition.PSAlphaInputs)

__declspec(noinline) void motion_sensor_begin_blips(void);

// Clears the motion sensor's render target and sets the states its blips are drawn with.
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
        g_render_state_cull_mode = 0x901;
        D3DDevice::SetRenderState(D3DRS_CULLMODE, 0x901);
        g_render_state_color_write_mask = 0x10101;
        D3DDevice::SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
        g_render_state_alpha_blend_enabled = 1;
        D3DDevice::SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
        g_render_state_source_blend = 1;
        D3DDevice::SetRenderState(D3DRS_SRCBLEND, 1);
        g_render_state_destination_blend = 1;
        D3DDevice::SetRenderState(D3DRS_DESTBLEND, 1);
        g_render_state_blend_operation = 0x8006;
        D3DDevice::SetRenderState(D3DRS_BLENDOP, 0x8006);
        g_render_state_alpha_test_enabled = 0;
        D3DDevice::SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        g_render_state_depth_function = 0x207;
        D3DDevice::SetRenderState(D3DRS_ZFUNC, 0x207);
        g_render_state_depth_bias = 0;
        D3DDevice::SetRenderState(D3DRS_ZBIAS, 0);
        vertex_shader_select_global(12);
        vertex_shader_apply(g_shader_storage.data);
        memset((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 1;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8040000;
        combiner_program_set((D3DPIXELSHADERDEF *)motion_sensor_blip_shader_base);
    }
}

#undef motion_sensor_blip_shader_base

// Draws one blip as a textured square with its size, intensity and color.
// @retail 0x254490
void __stdcall motion_sensor_draw_blip_quad(point2f const *arg_0, real arg_1, real arg_2, color3f const *arg_3, bool arg_4)
{
	s_bitmap_view *local_0 = bitmap_tag_get_first_bitmap(interface_globals_tag_at(12));
	s_bitmap_view *local_1 = bitmap_tag_get_first_bitmap(interface_globals_tag_at(13));
	if (bitmap_request_texture(local_0, 0.f) && bitmap_request_texture(local_1, 0.f))
	{
		s_bitmap_view *local_2 = arg_4 ? local_1 : local_0;
		if (local_2)
		{
			g_texture_stage_storage.textures[1][0] = bitmap_get_texture_wait(local_2, 0.f);
			long local_8 = *(short *)((byte *)local_2 + 6);
			long local_9 = *(short *)((byte *)local_2 + 4);
			g_texture_stage_dimensions.width[0] = local_9;
			g_texture_stage_dimensions.height[0] = local_8;
		}
		if (g_motion_sensor_blips_ready)
		{
			real local_4 = arg_2 * 2.f;
			point2f local_3 = *arg_0;
			texture_stages_apply();
			vertex_shader_apply(g_shader_storage.data);
			device_state_write_cached(D3DRS_CULLMODE, 0);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			D3DDevice::Begin(D3DPT_TRIANGLEFAN);
			vertex_color_set_scaled(arg_1, arg_3);
			static short const uv[4][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
			D3DDevice::SetVertexData2s(1, uv[0][0], uv[0][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, local_3.x - local_4, local_3.y + local_4, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[1][0], uv[1][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, local_3.x + local_4, local_3.y + local_4, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[2][0], uv[2][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, local_3.x + local_4, local_3.y - local_4, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2s(1, uv[3][0], uv[3][1]);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, local_3.x - local_4, local_3.y - local_4, 16777215.f, 16777215.f);
			D3DDevice_End();
		}
	}
}

// Adds the sweep and the mask to the drawn blips, then draws the sensor on the screen at its center.
// @retail 0x2548f0
void __stdcall motion_sensor_finish_and_composite(point2f const *arg_0, real arg_1)
{
	s_bitmap_view *local_0 = bitmap_tag_get_first_bitmap(interface_globals_tag_at(7));
	s_bitmap_view *local_1 = bitmap_tag_get_first_bitmap(interface_globals_tag_at(8));
	if (g_motion_sensor_blips_ready)
	{
		if (bitmap_request_texture(local_0, 0.f) && bitmap_request_texture(local_1, 0.f))
		{
			device_state_write_cached(D3DRS_CULLMODE, 0x901);
			device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
			device_state_write_cached(D3DRS_BLENDOP, 0x8006);
			device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
			device_state_write_cached(D3DRS_ZFUNC, 0x207);
			device_state_write_cached(D3DRS_ZBIAS, 0);
			texture_stage_bind_bitmap(0, (s_bitmap_element *)local_0, 0.f);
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
			vertex_shader_apply(g_shader_storage.data);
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
			D3DDevice::SetVertexData2f(1, arg_1 * 0.5f + 0.5f, 0.5f - arg_1 * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[0].x, corners[0].y, 16777215.f, 16777215.f);
			D3DDevice::SetVertexData2f(1, 0.5f - arg_1 * 0.5f, 0.5f - arg_1 * 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[1].x, corners[1].y, 16777215.f, 16777215.f);
			#pragma inline_depth(0)
			D3DDevice_SetVertexData2f(1, 0.5f - arg_1 * 0.5f, arg_1 * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[2].x, corners[2].y, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2f(1, arg_1 * 0.5f + 0.5f, arg_1 * 0.5f + 0.5f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, corners[3].x, corners[3].y, 16777215.f, 16777215.f);
			D3DDevice_End();
			texture_stage_bind_bitmap(0, (s_bitmap_element *)local_1, 0.f);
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
			byte local_6 = (byte)(long)(new_hud_get_opacity(g_render_view_storage.view_context.local_user) * 255.f);
			memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
			g_render_pixel_shader_definition.PSConstant0[0] = D3DCOLOR_ARGB(local_6, local_6, local_6, local_6);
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
			real local_7 = g_render_player_view_count > 1 ? 32.f : 42.f;
			real const *point_x = &arg_0->x;
			real const *point_y = &arg_0->y;
			texture_stages_apply();
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2s(1, 0, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - local_7, *point_y - local_7, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 1, 0);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + local_7, *point_y - local_7, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 1, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x + local_7, *point_y + local_7, 16777215.f, 16777215.f);
			D3DDevice_SetVertexData2s(1, 0, 1);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, *point_x - local_7, *point_y + local_7, 16777215.f, 16777215.f);
			D3DDevice_End();
			#pragma inline_depth(255)
		}
		else if (g_motion_sensor_blips_ready)
		{
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		}
	}
}
