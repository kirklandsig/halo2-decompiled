// @flags /O2 /Ob1 /arch:SSE /Gr
// The core of the renderer: the graphics device and its frame buffers, vertex programs, texture stages and
// render targets, and the queue of transparent items that are drawn from back to front. It also draws lens
// flares, sprites, light beams, placed models and quads, screen effects, interface quads and text, and it
// holds the start and the end of the whole program.

#include "filter_storage.h"
#include "x87_round.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "render_source_storage.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include "reset_storage.h"
#include "pool_storage.h"
#include "render_modes_storage.h"
#include "selected_source_pass.h"
#include "material_records_storage.h"
#include "palette_cache_storage.h"
#include "device_setup_storage.h"
#include "palette_storage.h"
#include "counters_storage.h"
#include "launch_stack_storage.h"
#include "font_loading_storage.h"
#include "shader_storage.h"
#include "render_state_storage.h"
#include "glyphs_storage.h"
#include "saved_frames_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "tag_links.h"
#include "vector_products.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include "quaternion_and_segment_math.h"
#include <xtl.h>
#include <string.h>
#include <math.h>
#include <xmmintrin.h>
#include "party_and_match_sessions.h"
#include "text_drawing_buffer.h"
#include "effects.h"
#include "render_view_records.h"
#include "timed_effect.h"

extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern byte *g_render_globals_definition;
extern byte g_render_shader_state_dirty;
extern long g_render_main_target_index;
#if !GAME_BUILD // in the game build these are entries of g_render_state_cache (render_state_cache.h)
extern dword  g_render_state_depth_function;
extern dword g_render_state_depth_write_enabled;
#endif
extern dword g_render_state_cache[];
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
bool texture_stage_try_tag_bitmap(long tag, short stage, short index);
void surface_select_with_viewport(short index, short element, bool use_depth);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
dword vertex_shader_select_global(long index);
PRIVATE inline dword select_shader_slot_default(long index);
PRIVATE inline bool apply_pixel_shader_program(D3DPIXELSHADERDEF const *program);
void texture_stages_apply(void);
void texture_stage_bind_render_target(short stage, short index);
bool texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority);
byte g_light_shader_rendering, g_light_bitmap_missing_seen;
#include "interface_draw_inputs.h"
long g_screen_effect_filter_targets[2];
extern byte g_first_person_rendering;
#include "texture_stage_storage.h"
#include "sampler_state.h"
#include "floor_to_long.h"
struct s_bitmap_element;
s_bitmap_element *bitmap_tag_get_bitmap(long tag, short bitmap);
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);
void texture_stage_bind_typed_bitmap(short stage, long fallback, long tag, short fallback_index, short index, real priority);
bool render_target_get_size(long index, long *width, long *height);
long render_target_get_screen_copy(void);
struct s_shader_cache;
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void __stdcall vertex_shader_apply(void *state);

// Draws one corner of a fan of 64 by 64 pixels and sets the texture coordinates of the next corner.
// A null current point opens the fan. A null next point on the last corner closes it.
PRIVATE __forceinline point2f const *draw_fan_edge(point2f const *current, point2f const *next)
{
    if (current)
    {
        D3DDevice_SetVertexData4f(0, 0.53125f + current->x * 64.0f,
            0.53125f + current->y * 64.0f, 16777215.0f, 16777215.0f);
        if (next)
            D3DDevice_SetVertexData2s(3, (short)next->x, (short)next->y);
        else
            D3DDevice_End();
    }
    else
        D3DDevice_Begin(D3DPT_TRIANGLEFAN);
    return next;
}

// Copies a part of the screen's alpha, under a round mask, into a 64 by 64 target.
// The bounds are the left, right, top and bottom edges in pixels.
// @retail 0x46230
void __stdcall lens_flare_capture_mask(short target, real const *bounds)
{
    texture_stage_bind_render_target(0, 0);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 2);
    sampler_state_write(0, D3DTSS_MINFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, 1);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x34), 0, 1, 0.0f);
    sampler_state_write(1, D3DTSS_ADDRESSU, 3);
    sampler_state_write(1, D3DTSS_ADDRESSV, 3);
    sampler_state_write(1, D3DTSS_MAGFILTER, 2);
    sampler_state_write(1, D3DTSS_MINFILTER, 2);
    sampler_state_write(1, D3DTSS_MIPFILTER, 2);
    sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(1, D3DTSS_COLORSIGN, 0);
    sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
    g_render_state_cache[_render_state_cull_mode] = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_render_state_cache[_render_state_color_write_mask] = 0x1010101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    g_render_state_cache[_render_state_alpha_blend_enabled] = 0; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
    g_render_state_cache[_render_state_alpha_test_enabled] = 0; D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_render_state_cache[_render_state_depth_mode] = 0; D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
    g_render_state_cache[_render_state_depth_bias] = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    select_shader_slot_default(1);
    vertex_shader_apply(g_shader_storage.binding_cache);
    real constants[32] = {
        bounds[1] - bounds[0], 0.0f, 0.0f, bounds[0],
        0.0f, bounds[3] - bounds[2], 0.0f, bounds[2],
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f
    };
    D3DDevice_SetVertexShaderConstant(-78, constants, 8);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0x21;
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSConstant0[0] = 0xc0000000;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x19110000;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x100c0;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x18;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    apply_pixel_shader_program(&g_render_pixel_shader_definition);
    surface_select_with_viewport(target, 0, false);
    texture_stages_apply();

    point2f const fan_0 = { 0.0f, 0.0f };
    point2f const fan_1 = { 1.0f, 0.0f };
    point2f const fan_2 = { 1.0f, 1.0f };
    point2f const fan_3 = { 0.0f, 1.0f };
    point2f const *corner = draw_fan_edge(NULL, &fan_0);
    D3DDevice_SetVertexData2s(3, (short)corner->x, (short)corner->y);
    corner = draw_fan_edge(corner, &fan_1);
    corner = draw_fan_edge(corner, &fan_2);
    corner = draw_fan_edge(corner, &fan_3);
    draw_fan_edge(corner, NULL);

    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
}

// Sets up round ground shadows unless the bitmap request is still pending. A missing tag skips the bind
// but still allows setup.
// @retail 0x32ac0
bool simple_shadow_begin(void)
{
    bool result = false;
    if (!texture_stage_try_tag_bitmap(*(long *)(g_render_globals_definition + 0x34), 0, 0))
    {
        g_render_shader_state_dirty = true;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        sampler_state_write(0, D3DTSS_ADDRESSU, 3);
        sampler_state_write(0, D3DTSS_ADDRESSV, 3);
        sampler_state_write(0, D3DTSS_MAGFILTER, 2);
        sampler_state_write(0, D3DTSS_MINFILTER, 2);
        sampler_state_write(0, D3DTSS_MIPFILTER, 2);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        texture_stages_apply();
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18140000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
        D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
        device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        device_state_write_cached(D3DRS_ZENABLE, 2);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
        device_state_write_cached(D3DRS_STENCILENABLE, 0);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_SRCBLEND, 0);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        vertex_shader_select_global(23);
        result = true;
    }
    return result;
}

bool render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);
void texture_stages_apply();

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
    byte is_pending_release;
    byte unknown96[2];
};
extern s_render_target g_render_targets[39];
bool render_target_get_size(long index, long *width, long *height);
void surface_select_with_viewport(short index, short element, bool use_depth);

PRIVATE __forceinline void write_texture_corners(real u, real v)
{
    D3DDevice_SetVertexData2f(1, u, v);
    D3DDevice_SetVertexData2f(2, u, v);
    D3DDevice_SetVertexData2f(3, u, v);
    D3DDevice_SetVertexData2f(4, u, v);
}

// Draws a full quad with the current shader into each level of a render target. The vertex program gets the
// level as a fraction from 0 to 1, or 0 for a single level.
// @retail 0x15ec0
void __stdcall render_target_fill_levels(long index)
{
    long width = 0;
    long height = 0;
    long count;
    s_render_target *entry = &g_render_targets[index];
    if (entry->data && !entry->is_pending_release)
        count = entry->element_count;
    else count = index == 0 || index == 3 ? 1 : 0;
    render_target_get_size(index, &width, &height);
    for (long level = 0; level < count; ++level)
    {
        real x = (real)width;
        real y = (real)height;
        real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
        real z = (ratio - g_render_clip_distances.lo * ratio) * 16777215.0f;
        if (z < 0.0f) z = 0.0f;
        else if (z > 16777215.0f) z = 16777215.0f;
        real w = (1.0f / g_render_clip_distances.hi) * 16777215.0f;
        if (w < 0.0f) w = 0.0f;
        else if (w > 16777215.0f) w = 16777215.0f;
        surface_select_with_viewport((short)index, (short)level, false);
        D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
        real fraction = count > 1 ? (real)level / (count - 1) : 0.0f;
        D3DDevice_SetVertexData4f(5, 0.0f, 0.0f, 0.0f, fraction);
        D3DDevice_SetVertexData4f(6, 0.0f, 0.0f, 0.0f, 0.0f);
        write_texture_corners(0.0f, 0.0f);
        D3DDevice_SetVertexData4f(0, 0.0f, 0.0f, z, w);
        write_texture_corners(1.0f, 0.0f);
        D3DDevice_SetVertexData4f(0, x, 0.0f, z, w);
        write_texture_corners(0.0f, 1.0f);
        D3DDevice_SetVertexData4f(0, 0.0f, y, z, w);
        write_texture_corners(1.0f, 1.0f);
        D3DDevice_SetVertexData4f(0, x, y, z, w);
        D3DDevice_End();
        width /= 2;
        height /= 2;
    }
}

__declspec(noinline) bool device_palette_new(long index, D3DPalette **out);
const long g_palette_color_count_table[4] = { 32, 64, 128, 256 };
// Creates a palette of 32 to 256 colors. The result reports creation even if no colors are copied.
// @retail 0x1d3f0
bool palette_create_from_colors(long index, void const *colors, D3DPalette **out)
{
	D3DPalette *palette = NULL;
	bool result;
	do
	{
		result = device_palette_new(index, &palette);
		if (!result || !colors)
			break;
		D3DCOLOR *destination = D3DPalette_Lock2(palette, 0);
		if (destination)
			memcpy(destination, colors, g_palette_color_count_table[index] * sizeof(D3DCOLOR));
		D3DPalette_Unlock(palette);
	} while (false);
	*out = palette;
	return result;
}

// Sets the addressing and filters of a texture stage from one of eight modes. Mode 0 repeats the texture, 2
// and 6 show the border color outside it and the others hold its edge. Modes 3 and 7 do not smooth the
// texels, and modes 3, 4 and 7 use no smaller levels.
// @retail 0x15780
void texture_stage_set_sampling_mode(long stage, long mode)
{
	sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
	sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
	switch (mode)
	{
	case 3: case 7:
		sampler_state_write(stage, D3DTSS_ADDRESSU, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSV, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSW, 3);
		sampler_state_write(stage, D3DTSS_MAGFILTER, 1);
		sampler_state_write(stage, D3DTSS_MINFILTER, 1);
		sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
		break;
	case 1: case 5:
		sampler_state_write(stage, D3DTSS_ADDRESSU, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSV, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSW, 3);
		sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
		sampler_state_write(stage, D3DTSS_MINFILTER, 2);
		sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
		break;
	case 0:
		sampler_state_write(stage, D3DTSS_ADDRESSU, 1);
		sampler_state_write(stage, D3DTSS_ADDRESSV, 1);
		sampler_state_write(stage, D3DTSS_ADDRESSW, 1);
		sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
		sampler_state_write(stage, D3DTSS_MINFILTER, 2);
		sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
		break;
	case 4:
		sampler_state_write(stage, D3DTSS_ADDRESSU, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSV, 3);
		sampler_state_write(stage, D3DTSS_ADDRESSW, 3);
		sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
		sampler_state_write(stage, D3DTSS_MINFILTER, 2);
		sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
		break;
	case 2: case 6:
		sampler_state_write(stage, D3DTSS_ADDRESSU, 4);
		sampler_state_write(stage, D3DTSS_ADDRESSV, 4);
		sampler_state_write(stage, D3DTSS_ADDRESSW, 4);
		sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
		sampler_state_write(stage, D3DTSS_MINFILTER, 2);
		sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
		break;
	default: __assume(0);
	}
}

short_rectangle2d g_screen_overlay_bounds;

void *g_render_device;

short bitmap_get_mipmap_count(short width, short height, short depth, short format,
	bool linear, short maximum_levels);
bool texture_create_2d(short format, byte linear, long width, long height,
	long levels, long usage_index, D3DTexture **out);
bool texture_build_cubemap(long edge, short format, long levels, long usage_index,
	D3DCubeTexture **out);
// usage_index comes first here, unlike in the two functions above, to match the original's code.
bool texture_build_volume(long usage_index, short format, long width, long height, long depth,
	long levels, D3DVolumeTexture **out);

/* A bitmap can come from a tag or be created at run time. */
struct s_bitmap_element
{
	dword signature;
	short width;
	short height;
	char depth;
	byte more_flags;
	short type;
	short format;
	word flags;
	short registration_point[2];
	short mipmap_count;
	byte unknown16[0x50 - 0x16];
	D3DResource *resource;
	void *base_address;
	byte unknown58[0x74 - 0x58];
};

// Creates an empty device texture for a bitmap: flat, volume or cube. Without a device it makes none and
// still returns true.
// @retail 0x1d000
bool bitmap_create_texture(byte *data)
{
	s_bitmap_element *bitmap = (s_bitmap_element *)data;

	bitmap->resource = NULL;
	short levels = bitmap_get_mipmap_count(bitmap->width, bitmap->height, bitmap->depth,
		bitmap->format, (bitmap->flags & 0x10) != 0, bitmap->mipmap_count);
	bitmap->mipmap_count = levels;

	if (g_render_device)
	{
		switch (bitmap->type)
		{
		case 0:
			return texture_create_2d(bitmap->format, (bitmap->flags & 0x10) != 0,
				bitmap->width, bitmap->height, levels, 0, (D3DTexture **)&bitmap->resource);
		case 1:
			return texture_build_volume(0, bitmap->format, bitmap->width, bitmap->height,
				bitmap->depth, levels, (D3DVolumeTexture **)&bitmap->resource);
		default:
			return texture_build_cubemap(bitmap->width, bitmap->format, levels, 0,
				(D3DCubeTexture **)&bitmap->resource);
		}
	}
	return true;
}

struct s_vertex_input_attribute
{
	long stream;
	long offset;
	long format;
	byte flag_c, flag_d;
	short unknown0e;
};

long vertex_element_get_device_type(long format);
long vertex_element_get_size(long format);

// Works out for each input of the vertex program its stream, offset and format. The tag of the program lists
// its inputs; a built in program has no tag and gets a fixed set of three.
// @retail 0x1c330
void vertex_shader_build_inputs(byte *context, s_vertex_input_attribute *output)
{
	memset(output, 0, 16 * sizeof(*output));
	long i;
	for (i = 0; i < 16; ++i)
		output[i].format = 2;
	long mapping[21];
	memset(mapping, 0xff, sizeof(mapping));
	byte *selection = context + *(long *)(context + 0x80) * 16;
	long tag = *(long *)(selection + 4);
	if (tag != NONE)
	{
		byte *definition = g_tag_instances[tag & 0xffff].bytes;
		byte *entry = *(byte **)(definition + 8) + *(long *)(selection + 8) * 0x1c;
		dword count = *(dword *)(entry + 4);
		dword j = 0;
		if (count > 0)
		{
			word *indices = *(word **)(entry + 8);
			do
			{
				mapping[*indices] = j;
				++j;
				++indices;
			} while (j < count);
		}
	}
	else
	{
		mapping[0] = 0;
		mapping[3] = 3;
		mapping[14] = 9;
	}
	for (long stream = 0; stream < *(long *)(context + 0x2d0) ||
		(*(long *)(context + 0x2d0) == 0 && (dword)stream < 16); ++stream)
	{
		char *source = *(char **)(context + 0x8c + stream * 4);
		if (source)
		{
			long offset = 0;
			for (dword element = 0; element < 10; ++element)
			{
				char *pair = source + 1 + element * 2;
				if (pair[0] >= 0)
				{
					long target = mapping[pair[0]];
					if (target >= 0)
					{
						s_vertex_input_attribute *entry = &output[target];
						entry->stream = stream;
						entry->offset = offset;
						entry->format = vertex_element_get_device_type(pair[1]);
						entry->flag_c = false;
						entry->flag_d = false;
					}
					long size = vertex_element_get_size(pair[1]);
					offset = (byte)size + offset;
				}
				else if (pair[0] == -2)
					offset += pair[1];
				else
					break;
			}
			*(char **)(context + 0xcc + stream * 4) = source;
			*(char **)(context + 0x8c + stream * 4) = NULL;
			context[0x20c] = 0;
		}
	}
}
long g_screen_overlay_pixels;
long g_screen_overlay_brightness;

// Sets the grayscale overlay for subsequent frames. The mode argument points to one byte per pixel.
// The count argument multiplies each pixel value before it is clamped to the range 0 to 255.
// @retail 0x13d50
void screen_overlay_set_image(short_rectangle2d const *bounds, long mode, long count)
{
	g_screen_overlay_pixels = mode;
	g_screen_overlay_bounds = *bounds;
	g_screen_overlay_brightness = count;
}

/* The device uses textures[0]. The next draw requests textures[1]. */
s_texture_stage_storage g_texture_stage_storage;
long g_5093d8;

#include "surface_resource_pairs.h"
D3DTexture *g_frame_buffer_textures[2];
D3DSurface *g_frame_buffer_surfaces[2], *g_frame_buffer_depth_surface, *g_frame_buffer_depth_color_surface;
D3DTexture *g_frame_buffer_depth_texture, *g_frame_buffer_depth_alternate_texture;
D3DSurface *g_shadow_map_color_surface;
D3DTexture *g_render_shared_target_texture;
D3DSurface *g_render_target_33_surface, *g_render_target_34_surface, *g_render_target_35_surface, *g_render_target_36_surface, *g_render_target_37_surface, *g_render_target_38_surface, *g_render_shared_depth_surface;

void texture_stages_apply(void);

struct s_screen_quad_vertex
{
	real x, y, u, v;
	dword color;
};

// Draws a quad from four corners with position, texture coordinates and color.
// @retail 0x363a0
void __stdcall interface_quad_draw_corners(void *vertices)
{
	if (g_frame_storage.mode == 0)
	{
		texture_stages_apply();
		D3DDevice::Begin(D3DPT_TRIANGLEFAN);
		s_screen_quad_vertex const *vertex = (s_screen_quad_vertex *)vertices;
		for (long i = 0; i < 4; ++i, ++vertex)
		{
			D3DDevice_SetVertexDataColor(9, vertex->color);
			D3DDevice_SetVertexData2f(3, vertex->u, vertex->v);
			D3DDevice_SetVertexData2f(0, vertex->x, vertex->y);
		}
		D3DDevice::End();
	}
}

// @retail 0x36880
void solid_rectangle_draw(s_short_rectangle const *rectangle, color4f const *color)
{
	// Written this way to match the original's code.
	s_short_rectangle const *const *rectangle_reference = &rectangle;
	texture_stages_apply();
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	D3DDevice_SetVertexData4f(9, color->red, color->green, color->blue, color->alpha);
	for (short i = 0; i < 4; ++i)
	{
		bool top = i < 2;
		bool right = i == 1 || i == 2;
		short y = top ? (*rectangle_reference)->top : (*rectangle_reference)->bottom;
		short x = right ? (*rectangle_reference)->right : (*rectangle_reference)->left;
		D3DDevice_SetVertexData2f(0, (real)x, (real)y);
	}
	D3DDevice::End();
}

// Releases the back buffers and the depth buffer and frees the textures made on them.
// @retail 0x14980
void frame_buffers_release(void)
{
	if (g_frame_buffer_surfaces[0])
	{
		D3DResource_Release(g_frame_buffer_surfaces[0]);
		g_frame_buffer_surfaces[0] = NULL;
	}
	if (g_frame_buffer_surfaces[1])
	{
		D3DResource_Release(g_frame_buffer_surfaces[1]);
		g_frame_buffer_surfaces[1] = NULL;
	}
	if (g_frame_buffer_depth_surface)
	{
		D3DResource_Release(g_frame_buffer_depth_surface);
		g_frame_buffer_depth_surface = NULL;
	}
	long i = 0;
	do
	{
		if (g_frame_buffer_textures[i])
		{
			if (!VirtualFree(g_frame_buffer_textures[i], 0, MEM_RELEASE)) GetLastError();
			g_frame_buffer_textures[i] = NULL;
		}
		++i;
	} while (i < 2);
	if (g_frame_buffer_depth_texture)
	{
		if (!VirtualFree(g_frame_buffer_depth_texture, 0, MEM_RELEASE)) GetLastError();
		g_frame_buffer_depth_texture = NULL;
	}
	if (g_frame_buffer_depth_alternate_texture)
	{
		if (!VirtualFree(g_frame_buffer_depth_alternate_texture, 0, MEM_RELEASE)) GetLastError();
		g_frame_buffer_depth_alternate_texture = NULL;
	}
	if (g_frame_buffer_depth_color_surface)
	{
		if (!VirtualFree(g_frame_buffer_depth_color_surface, 0, MEM_RELEASE)) GetLastError();
		g_frame_buffer_depth_color_surface = NULL;
	}
}
real g_render_viewport_scale = 1.0f;
extern byte g_object_camera_replaces_view;
extern __int64 g_render_frame_count;
#include "texture_stage_dimensions.h"
s_texture_stage_dimensions g_texture_stage_dimensions;

#include "bitmap_texture_fetch.h"
struct s_bitmap_view;
extern byte *g_render_globals_definition;

PRIVATE inline D3DTexture *cached_bitmap_texture(s_bitmap_view *bitmap)
{
    s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
    D3DTexture *texture = NULL;
    if (view->last_frame > g_texture_cache_frame_index)
        texture = view->texture;
    return texture;
}

// Reuses a texture while its frame stamp is ahead of the cache frame. Otherwise the cache lookup and
// any fetch use the caller's flags and priority.
PRIVATE __forceinline D3DTexture *fetch_bitmap_texture(s_bitmap_view *bitmap, dword flags, real priority)
{
    s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
    D3DTexture *texture = cached_bitmap_texture(bitmap);
    if (!texture)
    {
        _mm_prefetch((char const *)&view->flags, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset1, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset2, _MM_HINT_T0);
        _mm_prefetch((char const *)view->texture, _MM_HINT_T0);
        texture = texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, flags, priority);
        if (!texture)
            texture = texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, flags, priority);
    }
    return texture;
}

// Gets the bitmap's texture, loading it and waiting for it when it is not in the cache.
// @retail 0x12310
D3DTexture *bitmap_get_texture_wait(s_bitmap_view *bitmap, real priority)
{
    return fetch_bitmap_texture(bitmap, 3, priority);
}

// Gets the bitmap's texture if it is in the cache, else asks for it without waiting.
// @retail 0x12360
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority)
{
    return fetch_bitmap_texture(bitmap, 2, priority);
}

// Gets the bitmap's texture in its full size, waiting for it to load.
// @retail 0x1cfb0
D3DTexture *bitmap_get_full_texture(s_bitmap_view *bitmap)
{
    return fetch_bitmap_texture(bitmap, 7, 0.0f);
}

struct s_bitmap_element;
s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index);

// Loads a bitmap's texture and makes it the one wanted in a texture stage, with its size.
// @retail 0x14390
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority)
{
    if (bitmap)
    {
        long slot = stage;
        g_texture_stage_storage.textures[1][slot] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, priority);
        long width = *(short *)((byte *)bitmap + 4);
        long height = *(short *)((byte *)bitmap + 6);
        g_texture_stage_dimensions.width[slot] = width;
        g_texture_stage_dimensions.height[slot] = height;
    }
    return true;
}

// Binds the indexed bitmap if ready, wrapping the index by the bitmap count. Returns true only if the
// request yields no texture. A missing tag or bitmap leaves the stage unchanged and returns false.
// @retail 0x14480
bool texture_stage_try_tag_bitmap(long tag, short stage, short index)
{
    // Written this way to match the original's code.
    short const *stage_reference = &stage;
    bool result = false;
    if (tag != NONE)
    {
        byte *group = g_tag_instances[tag & 0xffff].bytes;
        if (*(long const *)(group + 0x44) > 0)
        {
            s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, (short)(index % *(long const *)(group + 0x44)));
            if (bitmap)
            {
                if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
                    texture_stage_bind_bitmap(*stage_reference, bitmap, 0.0f);
                else result = true;
            }
        }
    }
    return result;
}

// Puts a bitmap of the wanted type, given as fallback, into a texture stage, or the default bitmap of that
// type when the tag has none.
// @retail 0x144f0
void texture_stage_bind_typed_bitmap(short stage, long fallback, long tag, short fallback_index, short index, real priority)
{
    if (tag != NONE)
    {
        byte *group = g_tag_instances[tag & 0xffff].bytes;
        if (*(long *)(group + 0x44) > 0)
        {
            s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, (short)(index % *(long *)(group + 0x44)));
            if ((long)*(short *)((byte *)bitmap + 0xa) == fallback)
            {
                texture_stage_bind_bitmap(stage, bitmap, priority);
                return;
            }
        }
    }
    long fallback_tag = *(long *)(g_render_globals_definition + fallback * 8 + 0x64);
    if (fallback_tag != NONE)
    {
        s_bitmap_element *bitmap = bitmap_tag_get_bitmap(fallback_tag, fallback_index);
        if (bitmap)
            texture_stage_bind_bitmap(stage, bitmap, priority);
    }
}

short g_texture_stage_bitmap_width, g_texture_stage_bitmap_height;

// Binds a bitmap and records its size. A missing tag, empty group or wrong type selects the default for
// that type. A pending request leaves the stage unchanged and returns true.
// @retail 0x14560
bool texture_stage_try_typed_bitmap(short stage, long tag, long fallback, short fallback_index, short index)
{
    bool result = false;
    s_bitmap_element *bitmap;
    if (tag != NONE)
    {
        byte *group = g_tag_instances[tag & 0xffff].bytes;
        if (*(long *)(group + 0x44) > 0)
        {
            bitmap = bitmap_tag_get_bitmap(tag, (short)(index % *(long *)(group + 0x44)));
            if (bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f))
            {
                if (*(short *)((byte *)bitmap + 0xa) == fallback)
                {
                    texture_stage_bind_bitmap(stage, bitmap, 0.0f);
                    g_texture_stage_bitmap_width = *(short *)((byte *)bitmap + 4);
                    g_texture_stage_bitmap_height = *(short *)((byte *)bitmap + 6);
                    goto done;
                }
            }
            else
            {
                result = true;
                goto done;
            }
        }
    }
    tag = *(long *)(g_render_globals_definition + fallback * 8 + 0x64);
    if (tag != NONE)
    {
        bitmap = bitmap_tag_get_bitmap(tag, fallback_index);
        if (bitmap)
        {
            texture_stage_bind_bitmap(stage, bitmap, 0.0f);
            g_texture_stage_bitmap_width = *(short *)((byte *)bitmap + 4);
            g_texture_stage_bitmap_height = *(short *)((byte *)bitmap + 6);
        }
    }
done:
    return result;
}

// Gets the address and the row pitch of a bitmap's texture so that its pixels can be written. Without wait
// the caller must know that the device does not read those pixels.
// @retail 0x1d5e0
void *bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch)
{
    void *result = NULL;
    D3DTexture *texture = bitmap_get_full_texture(bitmap);
    if (texture)
    {
        D3DLOCKED_RECT rectangle;
        dword flags = 0;
        if (!wait)
            flags = D3DLOCK_NOOVERWRITE;
        D3DTexture_LockRect(texture, 0, &rectangle, NULL, flags);
        *pitch = rectangle.Pitch;
        result = rectangle.pBits;
    }
    return result;
}

// Puts a bitmap of a tag into a texture stage, or the default bitmap when it has no such one.
// @retail 0x143c0
bool texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority)
{
    bool result = false;
    short slot = stage;
    if (tag == NONE)
    {
        tag = *(long *)(g_render_globals_definition + 0x64);
        index = 0;
    }
    if (tag != NONE)
    {
        byte *group = g_tag_instances[tag & 0xffff].bytes;
        _mm_prefetch((char const *)(*(byte **)(group + 0x48) + index * 0x74), _MM_HINT_T0);
        _mm_prefetch((char const *)g_texture_stage_dimensions.width, _MM_HINT_T0);
        if (index < 0 || index >= *(long *)(group + 0x44))
        {
            tag = *(long *)(g_render_globals_definition + 0x64);
            index = 0;
            group = g_tag_instances[tag & 0xffff].bytes;
        }
        if (group && *(long *)(group + 0x44) > 0)
        {
            byte *bitmap = (byte *)bitmap_tag_get_bitmap(tag, index);
            if (bitmap)
            {
                g_texture_stage_storage.textures[1][slot] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, priority);
                g_texture_stage_dimensions.width[slot] = *(short *)(bitmap + 4);
                g_texture_stage_dimensions.height[slot] = *(short *)(bitmap + 6);
                result = true;
            }
        }
    }
    return result;
}

void *render_target_get_surface(long index);
void *render_target_get_level_surface(long index, long element);
void *render_target_get_texture(long index);
bool render_target_get_size(long index, long *width, long *height);
long render_target_get_screen_copy(void);
bool render_target_bind_surfaces(D3DSurface *target, D3DSurface *depth, bool flag);

// Makes a render target the current one, with or without its depth buffer, and sets the viewport. Targets 0
// and 4 are the frame buffers, 3 is the depth buffer used as color, 9 the shadow map and 16 and 17 the 64 by
// 64 targets of the lens flares. Only the targets that hold a view of the screen use the frame's bounds.
// @retail 0x14bc0
void surface_select_with_viewport(short index, short element, bool use_depth)
{
	D3DSurface *target = NULL;
	D3DSurface *depth = NULL;
	bool flag = false;
	switch (index)
	{
	case 0: target = g_frame_buffer_surfaces[0]; depth = g_frame_buffer_depth_surface; flag = true; break;
	case 4: target = g_frame_buffer_surfaces[1]; flag = true; break;
	case 16: case 29: target = (D3DSurface *)g_surface_resource_pairs.pairs[0].surface; break;
	case 17: target = (D3DSurface *)g_surface_resource_pairs.pairs[1].surface; break;
	case 3: target = g_frame_buffer_depth_color_surface; depth = g_frame_buffer_depth_surface; flag = true; break;
	case 1: target = (D3DSurface *)render_target_get_surface(1); depth = g_frame_buffer_depth_surface; break;
	case 18: target = (D3DSurface *)render_target_get_surface(18); depth = g_frame_buffer_depth_surface; break;
	case 9:
		target = g_shadow_map_color_surface;
		depth = (D3DSurface *)render_target_get_surface(9);
		target->Size = depth->Size;
		target->Data = ((D3DSurface *)render_target_get_surface(9))->Data;
		break;
	case 10: case 11: case 12: case 25: case 26: case 27:
		target = (D3DSurface *)render_target_get_surface(index); depth = NULL; break;
	case 13: target = (D3DSurface *)render_target_get_level_surface(13, element); depth = NULL; break;
	case 19: target = (D3DSurface *)render_target_get_surface(19); depth = NULL; break;
	case 20: target = (D3DSurface *)render_target_get_surface(20); depth = NULL; break;
	case 23: depth = NULL; break;
	case 5: case 6: case 7: case 8: case 15:
		target = (D3DSurface *)render_target_get_surface(index); depth = g_frame_buffer_depth_surface; break;
	case 33: target = g_render_target_33_surface; depth = g_render_shared_depth_surface; break;
	case 34: target = g_render_target_34_surface; depth = g_render_shared_depth_surface; break;
	case 35: target = g_render_target_35_surface; depth = g_render_shared_depth_surface; break;
	case 36: target = g_render_target_36_surface; depth = g_render_shared_depth_surface; break;
	case 37: target = g_render_target_37_surface; depth = g_render_shared_depth_surface; break;
	case 38: target = g_render_target_38_surface; depth = g_render_shared_depth_surface; break;
	case 22: target = (D3DSurface *)render_target_get_surface(22); depth = NULL; break;
	case 21: target = (D3DSurface *)render_target_get_surface(21); depth = NULL; break;
	case 14: break;
	default: __assume(0);
	}
	render_target_bind_surfaces(target, use_depth ? depth : NULL, flag);
	D3DVIEWPORT8 viewport;
	if (g_frame_storage.mode == 2)
	{
		viewport.X = 0; viewport.Y = 0;
		viewport.Width = 128; viewport.Height = 128;
	}
	else if (index == 0 || index == 2 || index == 1 || index == 18 || index == render_target_get_screen_copy())
	{
		real scale;
		if (index == render_target_get_screen_copy())
		{
			if (g_frame_storage.scaled)
			{
				viewport.X = 0; viewport.Y = 0;
				viewport.Width = 640; viewport.Height = 480;
				goto viewport_ready;
			}
			scale = 1.0f;
		}
		else
		{
			if (g_frame_storage.scaled && !g_object_camera_replaces_view)
				scale = g_render_viewport_scale < 0.0625f ? 0.0625f : g_render_viewport_scale > 1.0f ? 1.0f : g_render_viewport_scale;
			else
				scale = 1.0f;
		}
		viewport.X = (long)((short)g_frame_storage.left * (double)scale);
		viewport.Y = (long)((short)g_frame_storage.top * (double)scale);
		viewport.Width = (long)(((short)g_frame_storage.right - (short)g_frame_storage.left) * (double)scale);
		viewport.Height = (long)(((short)g_frame_storage.bottom - (short)g_frame_storage.top) * (double)scale);
	}
	else
	{
		D3DSURFACE_DESC desc;
		D3DSurface_GetDesc(target, &desc);
		viewport.X = 0; viewport.Y = 0;
		viewport.Width = desc.Width; viewport.Height = desc.Height;
	}
viewport_ready:
	viewport.MinZ = 0.0f;
	viewport.MaxZ = 1.0f;
	D3DDevice_SetViewport(&viewport);
}

// Selects a render target as a texture and records its dimensions. Targets 0 and 23 use the previous
// frame's buffer index and target 4 uses the current one. Targets 33 through 38 share a texture.
// @retail 0x14f60
void texture_stage_bind_render_target(short stage, short index)
{
	D3DBaseTexture *texture = NULL;
	struct { long width; long height; } dimensions = { 0, 0 };
	render_target_get_size(index, &dimensions.width, &dimensions.height);
	long texture_slot = stage;
	g_texture_stage_dimensions.width[texture_slot] = dimensions.width;
	g_texture_stage_dimensions.height[texture_slot] = dimensions.height;
	switch (index)
	{
	case 0: texture = g_frame_buffer_textures[(g_render_frame_count - 1) % 2]; break;
	case 4: texture = g_frame_buffer_textures[g_render_frame_count % 2]; break;
	case 16: case 29: texture = (D3DBaseTexture *)g_surface_resource_pairs.pairs[0].texture; break;
	case 17: texture = (D3DBaseTexture *)g_surface_resource_pairs.pairs[1].texture; break;
	case 3: texture = g_frame_buffer_depth_texture; break;
	case 24: texture = g_frame_buffer_depth_alternate_texture; break;
	case 1: texture = (D3DBaseTexture *)render_target_get_texture(1); break;
	case 18: texture = (D3DBaseTexture *)render_target_get_texture(18); break;
	case 19: texture = (D3DBaseTexture *)render_target_get_texture(19); break;
	case 23: texture = g_frame_buffer_textures[(g_render_frame_count - 1) % 2]; break;
	case 13: texture = (D3DBaseTexture *)render_target_get_texture(13); break;
	case 20: texture = (D3DBaseTexture *)render_target_get_texture(20); break;
	case 33: case 34: case 35: case 36: case 37: case 38: texture = g_render_shared_target_texture; break;
	case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 15: case 21: case 22: case 25: case 26: case 27:
		texture = (D3DBaseTexture *)render_target_get_texture(index); break;
	case 14: break;
	default: __assume(0);
	}
	g_texture_stage_storage.textures[1][texture_slot] = texture;
}

struct s_mask_offset
{
	short x;
	short y;
};

s_mask_offset const g_stipple_pixel_order_table[16] =
{
	{0, 0}, {2, 2}, {0, 2}, {2, 0},
	{1, 1}, {3, 3}, {3, 1}, {1, 3},
	{0, 1}, {2, 3}, {3, 0}, {1, 2},
	{1, 0}, {3, 2}, {0, 3}, {2, 1}
};

// Builds the 17 stipple patterns of 32 by 32 pixels, from empty to full, that stand for opacity.
// @retail 0x1c1b0
void stipple_patterns_build(void)
{
	memset(g_reset_storage.texture_masks, 0, sizeof(g_reset_storage.texture_masks));
	for (long count = 0; count <= 16; count++)
	{
		long x;
		dword *mask = g_reset_storage.texture_masks[count];
		for (x = 0; x < 32; x += 4)
		{
			long base = x;
			for (long rows = 8; rows > 0; rows--, base += 128)
			{
				for (long i = 0; i < count; i++)
				{
					long bit = g_stipple_pixel_order_table[i].y * 32 + base + g_stipple_pixel_order_table[i].x;
					long word_index = bit / 32;
					mask[word_index] |= 1 << (bit % 32);
				}
			}
		}
	}
}

// Sets the color and depth surfaces of the device if they differ from the current ones.
// @retail 0x1cd30
bool render_target_bind_surfaces(D3DSurface *target, D3DSurface *depth, bool flag)
{
	if (g_texture_stage_storage.target != target || g_texture_stage_storage.depth != depth)
	{
		if (g_texture_stage_storage.target && target && target->Common == g_texture_stage_storage.target->Common && target->Format == g_texture_stage_storage.target->Format && target->Size == g_texture_stage_storage.target->Size)
			D3DDevice_SetRenderTargetFast(target, depth, 0);
		else
			D3DDevice_SetRenderTarget(target, depth);
		g_texture_stage_storage.target = target;
		g_texture_stage_storage.depth = depth;
		g_texture_stage_storage.target_flag = flag;
	}
	return true;
}

PRIVATE inline real clamp_callback(real x, real low, real high);

PRIVATE inline void vertex_constants_apply(long first, real const *values, long count)
{
	D3DDevice_SetVertexShaderConstant(first, values, count);
}

PRIVATE inline void apply_vertex_alpha(real alpha)
{
	alpha = clamp_callback(alpha, 0.0f, 1.0f);
	D3DDevice::SetVertexData2f(8, alpha, 0.0f);
}

// Gets the stipple pattern for an opacity from 0 to 1.
// @retail 0x1c290
dword *opacity_mask_for_value(real value)
{
	long index = real_to_long(value * 16.0f);
	if (index < 0)
		index = 0;
	else if (index > 16)
		index = 16;
	return g_reset_storage.texture_masks[index];
}

struct s_shader_pixel_program_view
{
	byte field_0000[0x1424];
	D3DPIXELSHADERDEF program;
	bool changed;
};

// Sends the shader state's pixel program to the device and clears its changed mark.
// @retail 0x1b050
void shader_state_apply_pixel_program(s_shader_pixel_program_view *state)
{
	D3DDevice_SetPixelShaderProgram(&state->program);
	state->changed = false;
}

// @retail 0x15180
void combiner_program_set(D3DPIXELSHADERDEF const *program)
{
	D3DDevice_SetPixelShaderProgram(program);
}

// Uploads the three rows of one transform to the vertex constants of the first node.
// @retail 0x151c0
void vertex_constants_set_transform(real const *constants)
{
	D3DDevice_SetVertexShaderConstantFast(-46, constants, 3);
	g_5093d8 = 0;
}

// Sets the device's pixel shader program and returns true.
// @retail 0x1ccf0
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program)
{
	D3DDevice_SetPixelShaderProgram(program);
	return true;
}

PRIVATE inline bool apply_pixel_shader_program(D3DPIXELSHADERDEF const *program)
{
	D3DDevice::SetPixelShaderProgram(program);
	return true;
}

// Sets the wanted texture of each of the four stages where it differs from the current one.
// @retail 0x1cf50
void texture_stages_apply()
{
	IDirect3DBaseTexture8 **wanted = g_texture_stage_storage.textures[1];
	for (long stage = 0; stage < 4; wanted++, stage++)
	{
		IDirect3DBaseTexture8 **current = wanted - 4;
		if (*current != *wanted)
		{
			D3DDevice_SetTexture(stage, *wanted);
			*current = *wanted;
		}
	}
}

// Sets the wanted textures of all four stages, whether they changed or not.
// @retail 0x1cf80
void texture_stages_apply_all(void)
{
	for (long stage = 0; stage < 4; stage++)
	{
		D3DDevice_SetTexture(stage, g_texture_stage_storage.textures[1][stage]);
		g_texture_stage_storage.textures[0][stage] = g_texture_stage_storage.textures[1][stage];
	}
}

// Sets the wanted textures and draws an indexed primitive.
// @retail 0x1c8a0
bool __stdcall geometry_draw_indexed(D3DPRIMITIVETYPE type, word const *indices, long count)
{
	texture_stages_apply();
	D3DDevice_DrawIndexedVertices(type, count, indices);
	return true;
}

struct s_network_session_state_view
{
	byte unknown00[0x741c];
	long session_state;
};

// Gets the session that the current network mode works on; false if there is none in use.
// @retail 0x597d0
bool network_session_manager_get_active(s_network_session_state_view **out)
{
	bool result = false;
	long mode = 0;
	if (g_session_lifecycle_state.initialized)
		mode = g_session_lifecycle_state.state;

	switch (mode)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
		result = false;
		if (g_session_lifecycle_state.initialized)
		{
			s_network_session_state_view *object = g_session_lifecycle_state.session_a;
			if (object->session_state)
			{
				if (out)
					*out = object;
				result = true;
			}
		}
		break;
	case 7:
	case 8:
	case 9:
		result = false;
		if (g_session_lifecycle_state.initialized)
		{
			s_network_session_state_view *object = g_session_lifecycle_state.session_b;
			if (object->session_state)
			{
				if (out)
					*out = object;
				result = true;
			}
		}
		break;
	}
	return result;
}


struct s_shader_entry
{
	long field_00;
	dword input_count;
	word *inputs;
	long byte_count;
	dword *program;
	byte field_14[8];
};

struct s_shader_tag
{
	long field_00;
	dword entry_count;
	s_shader_entry *entries;
};

struct s_shader_program
{
	dword const *program;
	long field_04;
	dword byte_count;
	long immediate_vertex_format;
	real field_10;
};

extern s_shader_program g_render_builtin_vertex_shader_table[1];

// Gets the code of a vertex program from a tag or from the built in list, and its length in instructions of
// 16 bytes.
// @retail 0x1c2e0
dword const *vertex_shader_get_program(long tag, long index, long *count)
{
	dword const *result;
	if (tag != NONE)
	{
		s_shader_entry *entry = &((s_shader_tag *)g_tag_instances[tag & 0xffff].bytes)->entries[index];
		result = entry->program;
		if (count)
			*count = entry->byte_count >> 4;
	}
	else
	{
		result = g_render_builtin_vertex_shader_table[index].program;
		if (count)
			*count = g_render_builtin_vertex_shader_table[index].byte_count >> 4;
	}
	return result;
}

// Modes 0, 1 and 2 select the program with the same index. Mode 3 selects index + 2 if the tag has
// that program and falls back to program 0 otherwise.
// @retail 0x1cb20
inline long vertex_shader_get_variant(long mode, dword index, long tag)
{
	/* Written this way to match the original's code. */
	dword const *index_reference = &index;
	switch (mode)
	{
	case 1: return 1;
	case 2: return 2;
	case 3:
		if (*index_reference + 2 < ((s_shader_tag *)g_tag_instances[tag & 0xffff].bytes)->entry_count)
			return *index_reference + 2;
	case 0: return 0;
	default: __assume(0);
	}
}

// Gets a mask of the inputs that a vertex program reads.
// @retail 0x1cb70
dword vertex_shader_get_input_mask(long tag, long index)
{
	dword result = 0;
	s_shader_entry *entry = &((s_shader_tag *)g_tag_instances[tag & 0xffff].bytes)->entries[index];
	for (dword i = 0; i < entry->input_count; i++)
		result |= 1 << entry->inputs[i];
	return result;
}

#include "shader_cache.h"

// Sends the changed streams, inputs and vertex program to the device. The streams of the next draw are then
// added from the first one again.
// @retail 0x1c710
void __stdcall vertex_shader_apply(void *memory)
{
	s_shader_cache *state = (s_shader_cache *)memory;
	bool changed = false;
	if (state->descriptors_changed)
		vertex_shader_build_inputs((byte *)state, (s_vertex_input_attribute *)state->vertex_attributes);
	if (state->descriptors_changed || state->streams_changed)
	{
		D3DDevice_SetVertexShaderInputDirect(
			state->stream_count > 0 ? (D3DVERTEXATTRIBUTEFORMAT *)state->vertex_attributes : NULL,
			state->stream_count,
			state->stream_count > 0 ? (D3DSTREAM_INPUT *)state->streams : NULL);
		state->streams_changed = false;
		changed = true;
	}
	if (state->program_changed || state->descriptors_changed)
	{
		changed = true;
		D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)state->vertex_attributes, state->program_start);
		state->program_changed = false;
	}
	state->stream_count = 0;
	if (changed)
		state->descriptors_changed = false;
}

// Starts with eight empty program slots and no vertex streams selected.
// @retail 0x1c4a0
s_shader_cache::s_shader_cache()
{
	streams_changed = false;
	descriptors_changed = false;
	stream_count = 0;
	for (long i = 0; i < 8; i++)
	{
		bindings[i].field_0c = NONE;
		bindings[i].tag = NONE;
		bindings[i].index = NONE;
	}
	active = NONE;
	for (long j = 0; j < 16; j++)
		wanted[j] = NULL;
	for (long k = 0; k < 16; k++)
	{
		streams[k].offset = 0;
		streams[k].stride = 0;
		streams[k].vertex_source = 0;
	}
}

// Clears all vertex streams and their layouts and marks them as changed.
// @retail 0x1c6b0
void vertex_streams_reset(void *memory)
{
	s_shader_cache *state = (s_shader_cache *)memory;
	state->stream_count = 0;
	state->streams_changed = true;
	state->descriptors_changed = true;
	for (long i = 0; i < 16; i++)
	{
		state->streams[i].offset = 0;
		state->streams[i].stride = 0;
		state->streams[i].vertex_source = 0;
	}
	state->descriptors_changed = true;
	memset(state->current, 0, sizeof(state->current));
	memset(state->wanted, 0, sizeof(state->wanted));
}

// Loads a vertex program into slot 0. Only a change of tag or program index clears the old streams.
// @retail 0x1c590
void vertex_shader_load(s_shader_cache *state, long tag, long index)
{
	long count;
	dword const *program = vertex_shader_get_program(tag, index, &count);
	state->active = 0;
	if (state->bindings[0].tag != tag || state->bindings[0].index != index)
	{
		state->bindings[0].field_00 = 0;
		state->bindings[0].tag = tag;
		state->bindings[0].index = index;
		state->bindings[0].field_0c = 0;
		D3DDevice_LoadVertexShaderProgram(program, 0);
		state->program_start = 0;
		state->program_changed = true;
		memset(state->current, 0, sizeof(state->current));
		state->descriptors_changed = true;
		for (long i = 0; i < 16; i++)
		{
			state->streams[i].offset = 0;
			state->streams[i].stride = 0;
			state->streams[i].vertex_source = 0;
		}
		state->streams_changed = true;
		state->stream_count = 0;
	}
}

// Adds the next vertex stream with its layout, and marks what changed. a is the buffer, b the stride and c
// the offset.
// @retail 0x1c620
inline void vertex_stream_add(s_shader_cache *state, long a, long b, long c, byte const *descriptor)
{
	long index = state->stream_count;
	if (state->streams[index].stride != b || state->streams[index].vertex_source != a || state->streams[index].offset != c)
	{
		state->streams[index].offset = c;
		state->streams[index].stride = b;
		state->streams[index].vertex_source = a;
		state->streams_changed = true;
	}
	state->wanted[index] = descriptor;
	if (state->current[index] != descriptor)
		state->descriptors_changed = true;
	state->stream_count++;
}

byte g_vertex_compression_constants_set;

extern byte *g_render_globals_definition;

struct s_shader_slot
{
	dword unknown00;
	long tag;
};

// Loads the program of a vertex shader tag that suits a mode, and returns its input mask.
// @retail 0x1cbb0
dword vertex_shader_select_variant(long mode, dword index, long tag)
{
	long const *mode_reference = &mode;
	long selected = vertex_shader_get_variant(*mode_reference, index, tag);
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, tag, selected);
	return vertex_shader_get_input_mask(tag, selected);
}

// Loads one of the global vertex shaders in the variant for a mode, and returns its input mask.
// @retail 0x1cbe0
inline dword vertex_shader_select_global_variant(long mode, dword index, long slot_index)
{
	s_shader_slot *slot = &(*(s_shader_slot **)(g_render_globals_definition + 0x5c))[slot_index];
	long selected = vertex_shader_get_variant(mode, index, slot->tag);
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, slot->tag, selected);
	return vertex_shader_get_input_mask(slot->tag, selected);
}

// Loads one of the global vertex shaders and returns its input mask.
// @retail 0x1cc30
dword vertex_shader_select_global(long index)
{
	s_shader_slot *slot = &(*(s_shader_slot **)(g_render_globals_definition + 0x5c))[index];
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, slot->tag, 0);
	return vertex_shader_get_input_mask(slot->tag, 0);
}

PRIVATE inline dword select_shader_slot_default(long index)
{
	s_shader_slot *slot = &(*(s_shader_slot **)(g_render_globals_definition + 0x5c))[index];
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, slot->tag, 0);
	return vertex_shader_get_input_mask(slot->tag, 0);
}

// Clears the slot of a vertex program when the cache throws its block out.
// @retail 0x1c7f0
void __stdcall vertex_shader_cache_release_block(long index)
{
	/* Written this way to match the original's code. */
	long const *reference = &index;
	s_shader_binding *binding = &((s_shader_cache *)g_shader_storage.binding_cache)->bindings[*reference & 0xffff];
	binding->field_0c = NONE;
	binding->tag = NONE;
	binding->index = NONE;
}

#include "physical_memory.h"

s_physical_object *g_vertex_shader_cache;

PRIVATE bool __stdcall shader_block_busy(long index)
{
	return false;
}

// Clears the texture stages and the bound target and creates the cache of vertex programs.
// @retail 0x1c810
void vertex_shader_cache_initialize(void)
{
	g_texture_stage_storage.unknown28 = false;
	g_texture_stage_storage.target = NULL;
	g_texture_stage_storage.depth = NULL;
	g_texture_stage_storage.target_flag = false;
	memset(g_texture_stage_storage.textures[0], 0, sizeof(g_texture_stage_storage.textures[0]));
	memset(g_texture_stage_storage.textures[1], 0, sizeof(g_texture_stage_storage.textures[1]));
	g_vertex_shader_cache = physical_memory_new("vertex shader lruv cache", 0x88, 0, 8,
		vertex_shader_cache_release_block, shader_block_busy, NULL, g_memory_virtual_allocator);
}



// @retail 0x1e8c0
long __stdcall transparent_plane_key_hash(char const *key)
{
	/* Written this way to match the original's code. */
	char const *const *reference = &key;
	return (*reference)[3] * 59 + (*reference)[2] * 53 + (*reference)[1] * 43 + (*reference)[0] * 17;
}

struct s_cache_key
{
	word key;
	word flags;
};

// @retail 0x1e8f0
long __stdcall transparent_plane_key_equal(s_cache_key const *a, s_cache_key const *b)
{
	/* Written this way to match the original's code. */
	s_cache_key const *const *first_key_pointer = &a;
	s_cache_key const *const *right_reference = &b;
	word right_flags = (*right_reference)->flags;
	word left_flags = (*first_key_pointer)->flags;
	if ((bool)(right_flags & 1) == (bool)(left_flags & 1) && (*first_key_pointer)->key == (*right_reference)->key &&
		(short)((left_flags ^ right_flags) & ~1) == 0)
		return 1;
	return 0;
}

struct s_cache_record
{
	long count;
	byte depth[8];
	byte active;
	byte unknown0d[0x63];
};

struct s_cache_record_state
{
	long count;
	dword first_draw_index;
	s_cache_record *records;
	void *buffer;
	byte is_depth_layer_active;
	bool available;
	byte unknown12[2];
};

s_cache_record_state g_transparent_queue;

struct hash_table;
extern hash_table *g_transparent_plane_table;

struct hash_node;
hash_node *hash_table_lookup_node(hash_table *table, void *key);

struct s_cache_lookup_key
{
	short index;
	word flag : 1;
	word part : 15;
	byte sort_plane[16];
};

// Finds the sort plane of a part of a cluster or an instanced geometry, or null.
// @retail 0x1e280
void *transparent_plane_find(short index, bool flag, short part)
{
	s_cache_lookup_key key;
	key.index = index;
	key.flag = flag;
	key.part = (word)part;
	hash_node *node = hash_table_lookup_node(g_transparent_plane_table, &key);
	if (node && *(byte **)node)
		return *(byte **)node + 4;
	return 0;
}

struct s_cache_hash_view
{
	byte unknown00[0x34];
	c_data_allocator *allocator;
};

// Frees the queue of transparent draws and the table of transparent planes.
// @retail 0x1e310
void transparent_queue_dispose(void)
{
	if (g_transparent_queue.records)
	{
		if (!VirtualFree(g_transparent_queue.records, 0, MEM_RELEASE)) GetLastError();
		if (!VirtualFree(g_transparent_queue.buffer, 0, MEM_RELEASE)) GetLastError();
	}
	((s_cache_hash_view *)g_transparent_plane_table)->allocator->deallocate(g_transparent_plane_table);
	g_transparent_plane_table = 0;
}

// Takes the next free item of the transparent queue, or null when all 1024 are used.
// @retail 0x1e2d0
s_cache_record *transparent_queue_new_item(void)
{
	s_cache_record *result = 0;
	if (g_transparent_queue.count < 1024)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		result->count = 0;
		g_transparent_queue.count++;
		result->active = 0;
	}
	else if (g_transparent_queue.available)
		g_transparent_queue.available = false;
	return result;
}

/* The inline copies of transparent_queue_new_item differ in how they clear and count records.
   They are written this way to match the original's code. */
static __forceinline s_cache_record *cache_record_new(void)
{
	s_cache_record *result = 0;
	if (g_transparent_queue.count < 1024)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		memset(&result->count, 0, sizeof(result->count));
		g_transparent_queue.count++;
		result->active = 0;
	}
	else if (g_transparent_queue.available)
		g_transparent_queue.available = false;
	return result;
}

static __forceinline s_cache_record *cache_record_take(void)
{
	s_cache_record *result = 0;
	if (g_transparent_queue.count < 1024)
	{
		result = &g_transparent_queue.records[g_transparent_queue.count];
		result->count = 0;
		g_transparent_queue.count++;
		result->active = 0;
	}
	else if (g_transparent_queue.available)
		g_transparent_queue.available = false;
	return result;
}

PRIVATE inline real render_bounds_midpoint(real const *pair)
{
    return (pair[0] + pair[1]) * 0.5f;
}

// Uploads the scales and offsets that unpack compressed positions (flag 1) and texture coordinates (flag 2).
// The bounds are pairs of lowest and highest values for x, y, z, u and v.
// @retail 0x1cdd0
void vertex_compression_set_constants(real const *bounds, long flags)
{
	real constants[12];
	constants[0] = 1.0f;
	constants[1] = 1.0f;
	constants[2] = 1.0f;
	constants[3] = 1.0f;
	constants[4] = 0.0f;
	constants[5] = 0.0f;
	constants[6] = 0.0f;
	constants[7] = 0.0f;
	constants[8] = 1.0f;
	constants[9] = 1.0f;
	constants[10] = 0.0f;
	constants[11] = 0.0f;
	bool active = false;
	if ((flags & 3) && bounds)
	{
		active = true;
		if (flags & 1)
		{
			constants[0] = (bounds[1] - bounds[0]) * 0.5f;
			constants[1] = (bounds[3] - bounds[2]) * 0.5f;
			constants[2] = (bounds[5] - bounds[4]) * 0.5f;
			constants[3] = 1.0f;
			constants[4] = (bounds[1] + bounds[0]) * 0.5f;
			constants[5] = (bounds[2] + bounds[3]) * 0.5f;
			constants[6] = (bounds[4] + bounds[5]) * 0.5f;
			constants[7] = 0.0f;
		}
		if (flags & 2)
		{
			constants[8] = (bounds[7] - bounds[6]) * 0.5f;
			constants[9] = (bounds[9] - bounds[8]) * 0.5f;
			constants[10] = (bounds[6] + bounds[7]) * 0.5f;
			constants[11] = render_bounds_midpoint(bounds + 8);
		}
	}
	if (active || g_vertex_compression_constants_set)
	{
		D3DDevice_SetVertexShaderConstantFast(74, constants, 3);
		g_vertex_compression_constants_set = active;
	}
}

/* Each vertex layout starts with its number, followed by attribute and format pairs. In place of an
   attribute, 0xfe skips as many bytes as the second value says and 0xff ends the layout. */
extern byte const g_vertex_stream_descriptor_table[63][21] =
{
	{ 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x01, 0x00, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x02, 0x00, 0x0e, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x03, 0x00, 0x02, 0x01, 0x04, 0xfe, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x04, 0x00, 0x0e, 0x01, 0x04, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x05, 0x00, 0x02, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x06, 0x00, 0x0e, 0xfe, 0x02, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x07, 0x00, 0x02, 0x01, 0x06, 0xfe, 0x01, 0x02, 0x06, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x08, 0x00, 0x0e, 0x01, 0x06, 0x02, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x09, 0x00, 0x02, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0a, 0x00, 0x0e, 0xfe, 0x02, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0b, 0x01, 0x04, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0c, 0x01, 0x05, 0x02, 0x05, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0d, 0x01, 0x06, 0x02, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0e, 0x01, 0x07, 0x02, 0x07, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x0f, 0x0a, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x10, 0x0a, 0x0e, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x11, 0x0a, 0x02, 0x0b, 0x04, 0xfe, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x12, 0x0a, 0x0e, 0x0b, 0x04, 0xfe, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x13, 0x0d, 0x04, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x14, 0x00, 0x02, 0xfe, 0x04, 0x10, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x15, 0x00, 0x0e, 0xfe, 0x02, 0x10, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x16, 0x00, 0x02, 0x01, 0x04, 0xfe, 0x03, 0x10, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x17, 0x00, 0x0e, 0x01, 0x04, 0xfe, 0x01, 0x10, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x18, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x19, 0x03, 0x0d, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1a, 0x04, 0x02, 0x05, 0x02, 0x06, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1b, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1c, 0x07, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1d, 0x07, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1e, 0x09, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x1f, 0x09, 0x0d, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x20, 0x03, 0x01, 0x04, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x21, 0x03, 0x0d, 0x04, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x22, 0x03, 0x01, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x23, 0x03, 0x0d, 0x04, 0x10, 0x05, 0x10, 0x06, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x24, 0x00, 0x01, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x25, 0x00, 0x03, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x26, 0x00, 0x03, 0x01, 0x01, 0x02, 0x01, 0x03, 0x01, 0x04, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x27, 0x00, 0x02, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x28, 0x00, 0x02, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x29, 0x00, 0x02, 0x03, 0x02, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2a, 0x00, 0x03, 0x01, 0x02, 0x02, 0x00, 0x03, 0x03, 0x04, 0x02, 0x05, 0x01, 0x06, 0x03, 0x07, 0x03, 0x09, 0x11, 0xff, 0x00 },
	{ 0x2b, 0x00, 0x0b, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2c, 0x00, 0x02, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2d, 0x00, 0x02, 0x03, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2e, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x2f, 0x0e, 0x06, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x30, 0x08, 0x10, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x31, 0x00, 0x03, 0x03, 0x01, 0x0e, 0x11, 0x0f, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x32, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x33, 0x00, 0x02, 0x04, 0x10, 0x06, 0x10, 0x05, 0x10, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x34, 0x00, 0x02, 0x03, 0x01, 0x09, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x35, 0x00, 0x02, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x36, 0x00, 0x02, 0x11, 0x02, 0x12, 0x02, 0x03, 0x01, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x37, 0x00, 0x02, 0x11, 0x10, 0x12, 0x10, 0x03, 0x0d, 0x0e, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x38, 0x13, 0x00, 0x14, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x39, 0x13, 0x08, 0x14, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3a, 0x00, 0x01, 0x01, 0x01, 0x05, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3b, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3c, 0x00, 0x02, 0x04, 0x02, 0x06, 0x02, 0x05, 0x02, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3d, 0x00, 0x02, 0x04, 0x10, 0x06, 0x10, 0x05, 0x10, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x3e, 0x00, 0x03, 0x03, 0x01, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
};

s_render_mode_pass const g_render_mode_pass_table[25] =
{
    { -1, 0, 0, 0.0f, 0, -1, 0, 0, -1, 1 },
    { 1, 1, 0, 0.0f, 0, 2, 1, 0, 0, 2 },
    { -1, 0, 0, 0.0f, 0, 14, 1, 0, 0, 3 },
    { -1, 0, 0, 0.0f, 0, 3, 1, 0, 0, 4 },
    { -1, 0, 0, 0.0f, 0, 3, 0, 0, 0, 5 },
    { -1, 0, 0, 0.0f, 0, 4, 0, 0, 0, 6 },
    { -1, 0x10, 0, 0.0f, 0, 5, 0, 0, 0, 7 },
    { -1, 0, 0, 0.0f, 0, 6, 0, 0, 0, 8 },
    { -1, 0, 0, 0.0f, 0, 7, 0, 0, 0, 9 },
    { -1, 0, 0, 0.0f, 0, 8, 0, 0, 2, 0xa },
    { -1, 0, 0, 0.0f, 0, 9, 0, 0, 2, 0xb },
    { -1, 0, 0, 0.0f, 0, 10, 0, 0, 1, 0xc },
    { -1, 0, 0, 0.0f, 0, 11, 0, 0, 1, 0xd },
    { -1, 0, 0, 0.0f, 0, 12, 0, 0, 1, 0xe },
    { 1, 0, 0, 0.0f, 0, 13, 0, 0, 1, 0xf },
    { -1, 0, 0, 0.0f, 0, 15, 1, 0, 0, 0x10 },
    { -1, 0, 0, 0.0f, 0, 16, 0, 0, 0, 0x11 },
    { -1, 0x10, 0, 0.0f, 0, 18, 0, 0, 0, 0x12 },
    { -1, 0, 0, 0.0f, 0, 15, 1, 0, 0, 0x13 },
    { 3, 0, 0, 0.0f, 0, 15, 0, 0, 0, 0x14 },
    { -1, 0, 0, 0.0f, 0, 14, 0, 0, 0, 0x15 },
    { -1, 0, 0, 0.0f, 0, 15, 0, 0, 0, 0x16 },
    { -1, 0, 0, 0.0f, 0, 24, 0, 0, 0, 0x17 },
    { -1, 0, 0, 0.0f, 0, 25, 0, 0, 0, 0x18 },
    { -1, 0, 0, 0.0f, 0, 26, 0, 0, 0, 0x38d1b717 },
};

extern dword const g_vertex_shader_builtin_code[85] =
{
	0x00152078, 0x00000000, 0x0056e000, 0x7c2a1000, 0x2ca00000,
	0x00000000, 0x0056e0aa, 0x7c021000, 0x23a00000, 0x00000000,
	0x00570000, 0x8c2a1000, 0x2cb00000, 0x00000000, 0x0096e615,
	0x38aaf856, 0x9ca00000, 0x00000000, 0x0096e601, 0x39fefaae,
	0x93a00000, 0x00000000, 0x00970615, 0x38ab1856, 0xdcb00000,
	0x00000000, 0x00d6201b, 0x08363800, 0x20b08800, 0x00000000,
	0x00d6401b, 0x08365800, 0x20b04800, 0x00000000, 0x00d6601b,
	0x08367800, 0x20b02800, 0x00000000, 0x00d6801b, 0x08369800,
	0x20b01800, 0x00000000, 0x02575215, 0xa42b586e, 0x6ca0f81c,
	0x00000000, 0x065740ab, 0xa5575bff, 0x13a10000, 0x00000000,
	0x00576015, 0xb42b7800, 0x2cb00000, 0x00000000, 0x00770015,
	0xa40012fe, 0x3ca00000, 0x00000000, 0x007720ab, 0xa4001006,
	0x73a00000, 0x00000000, 0x00772015, 0xb40012fe, 0x7cb00000,
	0x00000000, 0x0041401a, 0xc4355800, 0x20b0e800, 0x00000000,
	0x0056a015, 0xa42ab800, 0x2090c848, 0x00000000, 0x0056c0bf,
	0xa42ad800, 0x20a0c850, 0x00000000, 0x0056c015, 0xb57ed800,
	0x20a0c858, 0x00000000, 0x0081601a, 0xc5fe286a, 0xf0b0e801,
};

s_shader_program g_render_builtin_vertex_shader_table[1] =
{
	{ g_vertex_shader_builtin_code, NONE, 0x154, NONE, 1.0f }
};


struct s_stream_description
{
    byte format;
    byte stride;
    byte unknown02[6];
    long offset;
    long unknown0c;
    long buffer;
};

// @retail 0x1cda0
void vertex_stream_add_buffer(s_stream_description const *stream)
{
    vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, stream->buffer, stream->stride,
        stream->offset, g_vertex_stream_descriptor_table[stream->format]);
}

extern short g_video_refresh_rate;
extern byte g_video_widescreen_enabled;
byte g_video_letterbox_enabled, g_video_standard_is_pal, g_video_480p_enabled;
bool g_video_progressive_enabled;

// Reads the console's video standard, refresh rate, wide screen and progressive settings.
// @retail 0x123b0
void video_settings_read(void)
{
    dword standard = XGetVideoStandard();
    dword flags = XGetVideoFlags();
    if (standard == 3)
        g_video_refresh_rate = (byte)flags & 0x40 ? 60 : 50;
    byte low = (byte)(flags & 1);
    byte wide = (byte)((flags >> 4) & 1);
    flags &= 8;
    g_video_widescreen_enabled = low;
    g_video_letterbox_enabled = wide;
    g_video_progressive_enabled = (long)flags != 0;
    g_video_480p_enabled = flags ? 1 : 0;
    g_video_standard_is_pal = standard == 3;
}

long g_467004 = NONE;

// Unbinds the textures, index buffer and pixel shader and clears the pending texture bindings.
// @retail 0x13cd0
void render_device_unbind_resources(void)
{
    g_467004 = NONE;
    memset(g_texture_stage_storage.textures[1], 0, sizeof(g_texture_stage_storage.textures[1]));
    texture_stages_apply();
    D3DDevice_SetIndices(0, 0);
    D3DDevice_SetPixelShader(0);
}

#include "timed_effect.h"
extern long g_render_main_target_index;
s_timed_effect_globals *timed_effect_update(s_timed_effect_globals *result);
bool render_target_create_temporary(long index, long width, long height);
bool render_target_is_available(long index);
void timed_effect_finish_screen_capture(void);
void timed_effect_reset(void);
void __stdcall render_target_copy(long texture, long target);
void __stdcall render_filter_fade_saved_frame(real strength, real exponent);

// Takes a copy of the screen when asked and blends the copy over the new frame while it fades.
// @retail 0x13b90
void saved_screen_fade_draw(void)
{
    s_timed_effect_globals *state = timed_effect_update(NULL);
    if (state && state->fade_strength > 0.0f)
    {
        if (state->is_capture_requested)
        {
            if ((g_render_targets[18].data || render_target_create_temporary(18, 640, 480)) && render_target_is_available(18))
            {
                render_target_copy(g_render_main_target_index, 18);
                timed_effect_finish_screen_capture();
            }
            else
                timed_effect_reset();
        }
        render_filter_fade_saved_frame(state->fade_strength, state->current_fade_exponent);
    }
}

// Clears the color of the whole 640 by 480 screen to black, whatever the viewport is.
// @retail 0x14ac0
void render_target_clear_full_screen(void)
{
    D3DVIEWPORT8 viewport;
    D3DVIEWPORT8 saved;
    viewport.X = 0;
    viewport.Y = 0;
    viewport.Width = 640;
    viewport.Height = 480;
    viewport.MinZ = 0.0f;
    viewport.MaxZ = 1.0f;
    D3DDevice_GetViewport(&saved);
    D3DDevice_SetViewport(&viewport);
    D3DDevice_Clear(0, 0, 0xf0, 0, 0.0f, 0);
    D3DDevice_SetViewport(&saved);
}

long g_render_main_target_index;

// Clears the chosen parts of the current target. Flag 1 is all of the color, 2 to 0x10 are its single
// channels, 0x20 is the depth and 0x40 the stencil. For a scaled frame on main target 0, any such clear
// first clears the entire screen to black.
// @retail 0x14b60
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil)
{
    dword clear_flags = (flags & 1 ? 0xf0 : 0) | ((flags & 0x1e) << 3) | ((flags >> 5) & 3);
    if (clear_flags)
    {
        if (g_frame_storage.scaled && !g_render_main_target_index)
            render_target_clear_full_screen();
        D3DDevice_Clear(0, NULL, clear_flags, color, depth, stencil);
    }
}

// Gets the bitmap format for a device format, or -1, and whether that format is linear.
// @retail 0x1d4b0
void bitmap_format_from_surface_format(long format, bool alternate, long *result, bool *linear)
{
	*linear = false;
	switch (format)
	{
	case 0x10: case 0x11: case 0x12: case 0x13: case 0x16: case 0x17:
	case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: case 0x20:
	case 0x35: case 0x37: case 0x3d: case 0x3e: case 0x3f: case 0x40: case 0x41:
		*linear = true;
		break;
	}
	*result = NONE;
	switch (format)
	{
	case 25: *result = 0; break;
	case 0: *result = 1; break;
	case 1: *result = 2; break;
	case 26: *result = 3; break;
	case 5: *result = 6; break;
	case 2: *result = 8; break;
	case 4: *result = 9; break;
	case 7: *result = 10; break;
	case 6: *result = 11; break;
	case 12: *result = 14; break;
	case 14: *result = 15; break;
	case 15: *result = 16; break;
	case 11: *result = alternate ? 17 : 18; break;
	}
}
real g_render_near_depth, g_render_far_depth;

extern byte *g_bloom_settings;

// Gets the bloom's current base strength and its adjustment, faded between their start and end values.
// @retail 0x137a0
void __stdcall bloom_get_current_settings(real *first, real *second)
{
    real now = (real)g_frame_parameters.time;
    real *times;
    real *a;
    real *b;
    if (*g_bloom_settings)
    {
        times = (real *)(g_bloom_settings + 0x1c);
        a = (real *)(g_bloom_settings + 0x24);
        b = (real *)(g_bloom_settings + 0x2c);
    }
    else
    {
        times = (real *)(g_bloom_settings + 4);
        a = (real *)(g_bloom_settings + 0xc);
        b = (real *)(g_bloom_settings + 0x14);
    }
    real x, y;
    if (now <= times[0])
    {
        x = a[0];
        y = b[0];
    }
    else if (!(now > times[1]) && times[1] - times[0] > 0.0001f)
    {
        real fraction = (now - times[0]) / (times[1] - times[0]);
        x = (a[1] - a[0]) * fraction + a[0];
        y = (b[1] - b[0]) * fraction + b[0];
    }
    else
    {
        x = a[1];
        y = b[1];
    }
    *first = x;
    *second = y;
}

// Sets the device's depth clip planes to the current near and far values, ignoring its arguments.
// @retail 0x15720
void __stdcall render_depth_planes_apply(real x, real y)
{
    struct { real near_value; real far_value; } planes;
    planes.near_value = g_render_near_depth;
    planes.far_value = g_render_far_depth;
    x = planes.near_value;
    y = planes.far_value;
    real const *near_plane = &x;
    real const *far_plane = &y;
    D3DDevice_SetDepthClipPlanes(*near_plane, *far_plane, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
}



// Marks the depth layer inactive. If a depth layer mode is set, restores target 0 and the full depth range.
// @retail 0x13630
bool scene_restore_main_target(void)
{
    g_transparent_queue.is_depth_layer_active = false;
    if (g_render_current_depth_layer.mode)
    {
        g_render_near_depth = 0.0f;
        g_render_main_target_index = 0;
        g_render_far_depth = 16777215.0f;
        surface_select_with_viewport(0, 0, true);
        render_depth_planes_apply(0.0f, 0.0f);
    }
    return true;
}

byte g_light_pass_active;


// Ends the drawing of a light or shadow: stencil and scissors off, main target and depth range back.
// @retail 0x4a780
void light_pass_end(void)
{
    g_light_pass_active = false;
    g_render_state_cache[_render_state_stencil_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    D3DDevice_SetScissors(0, FALSE, 0);
    render_depth_planes_apply(0.0f, 0.0f);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
}

byte g_render_shader_state_dirty = true;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);

// Resets the shader state and marks the default render states to be set again.
// @retail 0x1bbd0
void shader_state_invalidate(void)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
}

typedef void (__stdcall *t_render_pair_callback)(long, long);
struct s_render_pair_request
{
    long first;
    long second;
    t_render_pair_callback callback;
};

// Resets the shader state and calls a queued callback with its two values.
// @retail 0x48e40
void __stdcall transparent_item_run_object_callback(s_render_pair_request const *request)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    request->callback(request->first, request->second);
}


byte g_transparent_queue_overflowed;

// Queues a callback with two values, such as an object and a datum, sorted by depth.
// @retail 0x47870
void transparent_queue_add_object_callback(long first, long second, point3f const *position, t_render_pair_callback callback)
{
    if (callback)
    {
        s_cache_record *record = transparent_queue_new_item();
        if (record)
        {
            real x = position->x - g_frame_storage.camera.position.x;
            real y = position->y - g_frame_storage.camera.position.y;
            real z = position->z - g_frame_storage.camera.position.z;
            record->count = 3;
            *(real *)record->depth = 0.0f - (g_frame_storage.camera.forward.k * z + g_frame_storage.camera.forward.j * y + g_frame_storage.camera.forward.i * x);
            *(void (__stdcall **)(s_render_pair_request const *))((byte *)record + 0x20) = transparent_item_run_object_callback;
            *(point3f *)((byte *)record + 0x64) = *position;
            s_render_pair_request *request = (s_render_pair_request *)((byte *)record + 0x24);
            request->first = first;
            request->second = second;
            request->callback = callback;
        }
        else if (!g_transparent_queue_overflowed)
            g_transparent_queue_overflowed = true;
    }
}


struct s_shader_constant_state
{
    byte unknown00[0x1630];
    real constants[16][4];
    long unknown1730;
    dword changed;
};

struct s_shader_vertex_attributes_view
{
	byte unknown00[0x1530];
	real values[16][4];
	byte unknown1630[0x100];
	dword changed;
};

// Sends the shader state's changed vertex attribute values to the device.
// @retail 0x18d70
void shader_state_apply_vertex_attributes(s_shader_vertex_attributes_view *state)
{
	dword remaining = state->changed;
	while (remaining)
	{
		long index;
		__asm
		{
			bsf ecx, remaining
			mov index, ecx
		}
		D3DDevice_SetVertexData4f(index, state->values[index][0], state->values[index][1],
			state->values[index][2], state->values[index][3]);
		remaining &= ~(1 << index);
		state->changed &= ~(1 << index);
	}
}

// Sends the shader state's changed vertex constants to the device.
// @retail 0x18e80
void shader_state_apply_vertex_constants(s_shader_constant_state *state)
{
    dword remaining = state->changed;
    while (remaining)
    {
        long index;
        __asm
        {
            bsf ecx, remaining
            mov index, ecx
        }
        D3DDevice_SetVertexShaderConstantFast(index - 78, state->constants[index], 1);
        remaining &= ~(1 << index);
        state->changed &= ~(1 << index);
    }
}

extern s_record_pool *g_object_lighting_cache_pool;
#include "target_cache_storage.h"

// @retail 0x3d270
void object_render_state_pool_create(void)
{
	g_object_lighting_cache_pool = data_new_inlined("cached object render states", 256, 256, 0, g_game_state_allocator);
	g_target_cache_storage.object_index = NONE;
}

typedef dword (__stdcall *t_cache_hash)(void const *);
typedef bool (__stdcall *t_cache_compare)(void const *, void const *);
__declspec(noinline) hash_table *fixed_hash_table_allocate(char const *name, long data_size, long bucket_count,
    t_cache_hash hash, t_cache_compare compare, long maximum_count, c_data_allocator *allocator);

// Allocates space for 1024 transparent draws, their sort indices and a table of 2048 planes.
// The return value checks only the draw records.
// @retail 0x1e110
bool transparent_queue_initialize(void)
{
    bool result = true;
    void *buffer = VirtualAlloc(0, 0x1c000, 0x101000, PAGE_READWRITE);
    if (!buffer) GetLastError();
    g_transparent_queue.records = (s_cache_record *)buffer;
    buffer = VirtualAlloc(0, 0x800, 0x101000, PAGE_READWRITE);
    if (!buffer) GetLastError();
    g_transparent_queue.buffer = buffer;
    g_transparent_queue.available = true;
    if (!g_transparent_queue.records)
        result = false;
    g_transparent_queue.count = 0;
    g_transparent_queue.first_draw_index = 0;
    g_transparent_queue.is_depth_layer_active = 0;
    g_transparent_plane_table = fixed_hash_table_allocate("transparent planes", 16, 4096,
        (t_cache_hash)transparent_plane_key_hash, (t_cache_compare)transparent_plane_key_equal, 2048, g_memory_virtual_allocator);
    return result;
}

bool hash_table_insert_copy(hash_table *table, void *key, void const *data);

struct s_cache_source_entries
{
    byte unknown00[0x158];
    long count;
    s_cache_lookup_key *entries;
};

// Adds the current level section's sort planes to the table used to order transparent draws.
// @retail 0x1e1c0
void transparent_planes_load(void)
{
    s_cache_source_entries *source = (s_cache_source_entries *)g_loaded_level_section;
    if (g_transparent_plane_table)
    {
        for (long i = 0; i < source->count; ++i)
        {
            s_cache_lookup_key *key = &source->entries[i];
            hash_table_insert_copy(g_transparent_plane_table, key, key->sort_plane);
        }
    }
}

struct s_shader_transform_row
{
    real x, y, z;
    long unused;
};

struct s_shader_transform_entry
{
    short first;
    word count;
};

struct s_shader_transform_table
{
    long unknown00;
    s_shader_transform_entry entries[16];
    s_shader_transform_row transforms[1][3];
};

s_shader_transform_table *g_render_model_transform_table;
extern byte g_effect_sprite_constants_stale;

// Uploads the node transforms of one entry of the current transform table, or an identity.
// @retail 0x151e0
void vertex_constants_set_current_nodes(long index)
{
    if (index != NONE)
    {
        s_shader_transform_table *data = g_render_model_transform_table;
        s_shader_transform_row *transform = data->transforms[data->entries[index].first];
        long count = data->entries[index].count * 3;
        D3DDevice_SetVertexShaderConstantFast(-46, transform, count);
        g_effect_sprite_constants_stale = true;
    }
    else
    {
        s_shader_transform_row transform[3];
        transform[0].x = 1.0f;
        transform[0].y = 0.0f;
        transform[0].z = 0.0f;
        transform[0].unused = 0;
        transform[1].x = 0.0f;
        transform[1].y = 1.0f;
        transform[1].z = 0.0f;
        transform[1].unused = 0;
        transform[2].x = 0.0f;
        transform[2].y = 0.0f;
        transform[2].z = 1.0f;
        transform[2].unused = 0;
        D3DDevice_SetVertexShaderConstantFast(-46, transform, 3);
    }
}


typedef void (__stdcall *t_1e4e0_callback)(void *);

struct s_transparent_draw_item
{
	long type;
	real depth;
	long flags;
	byte active;
	byte unknown0d[0x13];
	void (__stdcall *callback)(void *);
	byte payload[0x40];
	point3f position;
};


extern real g_stipple_opacity;
void sorted_records_draw_begin(void);
#include "array_sort.h"

struct s_depth_sort_record
{
	long type;
	real depth;
	long flags;
	byte active;
	byte unknown0d[3];
	plane3f plane;
	byte unknown20[0x44];
	point3f position;
};

// Returns true if the first item sorts after the second. Lower types draw first. Within a type, a sort
// plane puts items across the plane from the camera before the plane itself. Without a plane, smaller
// negated depths draw first (farthest first), with flags breaking ties.
// @retail 0x1e700
bool __stdcall transparent_items_compare(word first, word second, void const *context)
{
	s_depth_sort_record const *a = (s_depth_sort_record const *)context + (short)first;
	s_depth_sort_record const *b = (s_depth_sort_record const *)context + (short)second;
	int type_difference = a->type - b->type;
	long comparison = type_difference;
	if (!comparison)
	{
		if (a->active)
		{
			real point = b->position.z * a->plane.k;
			point += b->position.y * a->plane.j;
			point += b->position.x * a->plane.i;
			plane3f const *camera_plane = &a->plane;
			real camera = camera_plane->k * g_render_view_storage.camera.position.z + camera_plane->j * g_render_view_storage.camera.position.y;
			camera = camera + camera_plane->i * g_render_view_storage.camera.position.x;
			long camera_side = a->plane.d > camera ? 1 : 0;
			long point_side = a->plane.d > point ? 1 : 0;
			comparison = camera_side != point_side ? 1 : -1;
		}
		else if (b->active)
		{
			real point = a->position.z * b->plane.k;
			point += a->position.y * b->plane.j;
			point += a->position.x * b->plane.i;
			plane3f const *camera_plane = &b->plane;
			real camera = camera_plane->k * g_render_view_storage.camera.position.z + camera_plane->j * g_render_view_storage.camera.position.y;
			camera = camera + camera_plane->i * g_render_view_storage.camera.position.x;
			long camera_side = b->plane.d > camera ? 1 : 0;
			long point_side = b->plane.d > point ? 1 : 0;
			comparison = camera_side == point_side ? 1 : -1;
		}
		else if (a->depth > b->depth)
			comparison = 1;
		else if (b->depth > a->depth)
			comparison = -1;
		else
			comparison = a->flags - b->flags;
	}
	return comparison > 0;
}

// Sorts the transparent items from back to front, draws each one with its callback and sets the opacity back.
// @retail 0x1e370
void transparent_queue_draw(void)
{
	sorted_records_draw_begin();
	long first = g_transparent_queue.first_draw_index;
	word *indices = (word *)g_transparent_queue.buffer;
	for (long i = first; i < g_transparent_queue.count; ++i)
		indices[i - first] = (word)i;
	{
		c_array_sorter sorter;
		sorter.sort_2byte(indices, g_transparent_queue.count - first, transparent_items_compare, g_transparent_queue.records);
	}
	for (long i = 0; i < g_transparent_queue.count - (long)g_transparent_queue.first_draw_index; ++i)
	{
		s_transparent_draw_item *record = (s_transparent_draw_item *)&g_transparent_queue.records[((word *)g_transparent_queue.buffer)[i]];
		if (record->callback)
			record->callback(record->payload);
	}
	device_state_write_cached(D3DRS_STIPPLEENABLE, 0);
	// Written this way to match the original's code.
	if (!(fabs(*(real const *)&g_stipple_opacity - 1.0f) < 0.0001f))
	{
		long index = real_to_long(1.0f * 16.0f);
		if (index < 0)
			index = 0;
		else if (index > 16)
			index = 16;
		D3DDevice_SetStipple(g_reset_storage.texture_masks[index]);
		g_stipple_opacity = 1.0f;
	}
}

PRIVATE inline void apply_stipple_opacity(real opacity)
{
	opacity = clamp_callback(opacity, 0.0f, 1.0f);
	if (!(fabs(g_stipple_opacity - opacity) < 0.0001f))
	{
		D3DDevice_SetStipple(opacity_mask_for_value(opacity));
		g_stipple_opacity = opacity;
	}
}

// Queues a draw callback, sorted by the depth of a position. The callback gets a copy of the data, which must
// fit in the item's 64-byte payload. The size is unchecked. Returns false when the queue is full.
// @retail 0x1e4e0
bool transparent_queue_add_callback(long size, point3f const *position, t_1e4e0_callback callback, void const *data)
{
	bool result = false;
	s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_new();
	if (record)
	{
		vector3f delta;
		delta.i = position->x - g_frame_storage.camera.position.x;
		delta.j = position->y - g_frame_storage.camera.position.y;
		delta.k = position->z - g_frame_storage.camera.position.z;
		if (size)
			memcpy(record->payload, data, size);
		record->type = 3;
		record->flags = 0;
		record->callback = callback;
		real depth = g_frame_storage.camera.forward.k * delta.k;
		depth += g_frame_storage.camera.forward.j * delta.j;
		depth += g_frame_storage.camera.forward.i * delta.i;
		record->depth = 0.0f - depth;
		record->position = *position;
		result = true;
	}
	return result;
}


void __stdcall transparent_item_draw_geometry(void *payload);

// Queues a draw for transparent_item_draw_geometry. Arguments a, b and c start the draw, fill the vertices
// and finish the draw. Arguments d through g give the primitive, format, count and stride. The remaining
// 36 bytes hold a copy of the callback data. Returns false if the queue is full.
// @retail 0x1e5e0
bool transparent_queue_add_geometry(long size, long a, long b, long c,
	long d, long e, long f, long g, void const *data, point3f const *position)
{
	bool result = false;
	s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_take();
	if (record)
	{
		long *payload = (long *)record->payload;
		payload[0] = a;
		payload[1] = b;
		payload[2] = c;
		payload[3] = d;
		payload[4] = e;
		payload[5] = f;
		payload[6] = g;
		if (size > 0)
			memcpy(payload + 7, data, size);
		record->type = 3;
		record->flags = 0;
		record->callback = transparent_item_draw_geometry;
		vector3f delta;
		delta.i = position->x - g_frame_storage.camera.position.x;
		delta.j = position->y - g_frame_storage.camera.position.y;
		delta.k = position->z - g_frame_storage.camera.position.z;
		real depth = (real)(g_frame_storage.camera.forward.k * delta.k) + (real)(g_frame_storage.camera.forward.j * delta.j) + (real)(g_frame_storage.camera.forward.i * delta.i);
		record->depth = 0.0f - depth;
		record->position = *position;
		result = true;
	}
	return result;
}

__declspec(align(8)) DWORD const g_push_buffer_primitive_code_table[5] = {1, 2, 5, 8, 6};
bool g_render_push_buffer_warn_once = true;
typedef void (__stdcall *t_4b220_fill)(void *, long, void *);

// Draws vertices that a fill callback writes straight into the device's command buffer. Draws nothing in a
// mode other than 0 or when the vertices need 2043 words or more. Always returns NONE.
// @retail 0x4b220
long push_buffer_draw_vertices(long count, long mode, long primitive, long stride, t_4b220_fill fill, void *context)
{
	long result = NONE;
	long const *mode_reference = &mode;
	// Written this way to match the original's code.
	(void)&primitive;
	(void)&stride;
	(void)&fill;
	(void)&context;
	if (!*mode_reference)
	{
		dword words = (dword)(count * stride) >> 2;
		long requested = words + 5;
		if (requested < 2048)
		{
			texture_stages_apply();
			DWORD *push = D3DDevice_BeginPush(requested);
			*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
			*push++ = g_push_buffer_primitive_code_table[primitive];
			*push++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, words);
			fill(push, count * stride, context);
			push += words;
			*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
			*push++ = 0;
			D3DDevice_EndPush(push);
		}
		else if (g_render_push_buffer_warn_once)
			g_render_push_buffer_warn_once = false;
	}
	return result;
}

real *table_entry_data(long handle);

// Uploads the node transforms of one entry of a transform table, or an identity.
// @retail 0x152a0
void vertex_constants_set_nodes(long handle, long index)
{
    if (index != NONE)
    {
        s_shader_transform_table *data = (s_shader_transform_table *)table_entry_data(handle);
        s_shader_transform_row *transform = data->transforms[data->entries[index].first];
        long count = data->entries[index].count * 3;
        D3DDevice_SetVertexShaderConstantFast(-46, transform, count);
        g_effect_sprite_constants_stale = true;
    }
    else
    {
        s_shader_transform_row transform[3];
        transform[0].x = 1.0f;
        transform[0].y = 0.0f;
        transform[0].z = 0.0f;
        transform[0].unused = 0;
        transform[1].x = 0.0f;
        transform[1].y = 1.0f;
        transform[1].z = 0.0f;
        transform[1].unused = 0;
        transform[2].x = 0.0f;
        transform[2].y = 0.0f;
        transform[2].z = 1.0f;
        transform[2].unused = 0;
        D3DDevice_SetVertexShaderConstantFast(-46, transform, 3);
    }
}

long render_model_section_get_node(long element_index, long tag_index);

// Prefetches each complete 32-byte block and advances the caller's pointer by that many bytes.
PRIVATE __inline void prefetch_table_lines(byte *&data, long size)
{
	for (long i = size / 32; i > 0; --i, data += 32)
		_mm_prefetch((char const *)data, _MM_HINT_T0);
}

struct s_render_transform_record
{
	dword unknown00;
	long tag;
	long handle;
	dword flags;
	byte unknown10[0xc];
	transform4x3f const *transform;
};

// Uploads the transform or the node transforms of a visible entry to the vertex constants.
// @retail 0x4d830
void visible_entry_set_transform(s_render_transform_record const *record)
{
	if (record->transform)
	{
		real const *matrix = (real const *)record->transform;
		real constants[12];
		constants[0] = matrix[1];
		constants[1] = matrix[4];
		constants[2] = matrix[7];
		constants[3] = matrix[10];
		constants[4] = matrix[2];
		constants[5] = matrix[5];
		constants[6] = matrix[8];
		constants[7] = matrix[11];
		constants[8] = matrix[3];
		constants[9] = matrix[6];
		constants[10] = matrix[9];
		constants[11] = matrix[12];
		D3DDevice_SetVertexShaderConstantFast(-46, constants, 3);
		g_5093d8 = 0;
	}
	else if (record->handle != NONE)
	{
		byte *data = (byte *)table_entry_data(record->handle);
		long entry_count = *(word *)data;
		long size = 0;
		if (entry_count > 0)
			size = entry_count * 48 + 0x44;
		prefetch_table_lines(data, size);
		dword flags = record->flags;
		if ((flags & 0xe0000000) == 0x20000000)
		{
			long index = render_model_section_get_node((flags >> 9) & 0x1ff, record->tag);
			if (index != NONE)
			{
				s_shader_transform_table *table = (s_shader_transform_table *)table_entry_data(record->handle);
				s_shader_transform_row *constants;
				if (table->entries[flags & 15].count == 1)
					constants = table->transforms[table->entries[flags & 15].first];
				else
					constants = table->transforms[index];
				if (constants)
				{
					D3DDevice_SetVertexShaderConstantFast(-46, constants, 3);
					g_5093d8 = 0;
					return;
				}
			}
		}
		vertex_constants_set_nodes(record->handle, flags & 15);
	}
}


// Uploads the fog values for the vertex programs: the negated distance to the fog plane as a part of the
// planar fog's depth, from 0 to 1, and the intensities of the two fogs, that of the planar fog only when
// enabled.
// @retail 0x25ca0
void fog_set_vertex_constants(bool enabled)
{
    real constants[4];
    // constants[3] holds the reciprocal for a moment, to match the original's code.
    constants[3] = 1.0f / (0.0001f > g_render_view_storage.view_context.planar_fog_depth ? 0.0001f : g_render_view_storage.view_context.planar_fog_depth);
    real value = g_render_view_storage.view_context.fog_plane_distance * constants[3];
    value = 0.0f - value;
    constants[0] = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
    constants[1] = 0.0f;
    constants[2] = g_render_view_storage.view_context.primary_fog_intensity;
    constants[3] = enabled ? g_render_view_storage.view_context.planar_fog_intensity : 0.0f;
    D3DDevice_SetVertexShaderConstant(-81, constants, 1);
}

// @retail 0x1cd90
void vertex_shader_apply_current(void)
{
	vertex_shader_apply(g_shader_storage.binding_cache);
}

// Sets the vertex format for vertices that are sent one by one, and applies it.
// @retail 0x1ccb0
void vertex_format_select_immediate(long format)
{
	select_immediate_descriptor(format);
}

// Loads a built in vertex program and the immediate vertex format that goes with it.
// @retail 0x1cc60
void vertex_shader_select_built_in(long index)
{
	vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, NONE, index);
	select_immediate_descriptor(g_render_builtin_vertex_shader_table[index].immediate_vertex_format);
}

// Draws the transparent queue and drops the items that were drawn.
// @retail 0x40870
bool transparent_queue_draw_and_empty(void)
{
	transparent_queue_draw();
	g_transparent_queue.count = g_transparent_queue.first_draw_index;
	return true;
}

struct s_queued_material_payload
{
	void (__stdcall *begin)(void *);
	t_4b220_fill fill;
	void (__stdcall *end)(void *);
	long primitive;
	long format;
	long count;
	long stride;
	byte data[1];
};

// Draws an item of transparent_queue_add_geometry: resets the shader state, sets the vertex format and calls
// the optional callbacks before and after the draw.
// @retail 0x35b00
void __stdcall transparent_item_draw_geometry(void *payload)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_reset_storage.data);
	s_queued_material_payload *request = (s_queued_material_payload *)payload;
	if (request->begin)
		request->begin(request->data);
	select_immediate_descriptor(request->format);
	vertex_shader_apply(g_shader_storage.binding_cache);
	texture_stages_apply();
	push_buffer_draw_vertices(request->count, 0, request->primitive, request->stride, request->fill, request->data);
	if (request->end)
		request->end(request->data);
}

typedef bool (__stdcall *t_1f3a0_callback)(s_screen_quad_vertex *vertices, void *context);

// Draws a part of a character from the font bitmap as a colored quad. A callback may change the corners or,
// by returning false, stop the draw.
// @retail 0x1f3a0
void text_draw_glyph_quad(short const *rectangle, real x, real y, long width, long height,
    short u_offset, short v_offset, real scale, dword color,
    t_1f3a0_callback callback, void *context)
{
    s_screen_quad_vertex vertices[4];
    short u = rectangle[2] + u_offset;
    short v = rectangle[3] + v_offset;
    vertices[0].color = vertices[1].color = vertices[2].color = vertices[3].color = color;
    vertices[1].x = vertices[2].x = (real)width * scale + x;
    vertices[0].x = vertices[3].x = x;
    vertices[2].y = vertices[3].y = (real)height * scale + y;
    vertices[0].u = vertices[3].u = (real)u;
    vertices[1].u = vertices[2].u = (real)(u + width);
    vertices[0].v = vertices[1].v = (real)v;
    vertices[0].y = vertices[1].y = y;
    vertices[2].v = vertices[3].v = (real)(v + height);
    if (!callback || callback(vertices, context))
        interface_quad_draw_corners(vertices);
}

void __stdcall overlay_object_render(void *payload);
void __stdcall light_beam_draw(void *payload);
void __stdcall liquid_draw(void *payload);

/* Both depth group functions use this inline copy of transparent_queue_new_item. */
PRIVATE inline s_cache_record *cache_record_push(void)
{
    s_cache_record *result = 0;
    if (g_transparent_queue.count < 1024)
    {
        result = &g_transparent_queue.records[g_transparent_queue.count++];
        result->count = 0;
        result->active = 0;
    }
    else if (g_transparent_queue.available)
        g_transparent_queue.available = false;
    return result;
}

/* Copies a depth group's depth and position to whichever outputs are given. */
PRIVATE inline void depth_group_get(s_transparent_depth_group const *group, real *depth, point3f *position)
{
    if (depth)
        *depth = group->depth;
    if (position)
        *position = group->position;
}

/* Queues one item for each depth group of type 3, which overlay_object_render draws. */
// @retail 0x42760
void transparent_queue_add_single_groups(long flags)
{
    long count = ((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count;
    long i = 0;
    if (count > 0)
    {
        do
        {
            s_transparent_depth_group const *entry = &((s_depth_groups_storage *)g_material_records_storage.positions.entries)->entries[i];
            if (entry->type == 3)
            {
                s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_push();
                if (record)
                {
                    record->type = 3;
                    record->flags = 0;
                    record->callback = overlay_object_render;
                    real *depth = &record->depth;
                    depth_group_get(entry, depth, &record->position);
                    ((long *)record->payload)[0] = i;
                    ((long *)record->payload)[1] = flags;
                    *depth = 0.0f - *depth;
                }
            }
        } while (++i < count);
    }
}

struct s_light_beam_request
{
    long a, b;
    point3f position;
    vector3f first, second;
    real scale, width;
    vector3f third;
};

// Queues a light beam, a row of glowing sprites along a direction, for sorted drawing. a is the object, b the
// beam's tag, first the direction, second the up vector, width the opacity and third the color.
// @retail 0x42850
void light_beam_queue_draw(long a, long b, point3f const *position,
    vector3f const *first, vector3f const *second, real scale, real width,
    vector3f const *third)
{
    s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_take();
    if (record)
    {
        s_light_beam_request *payload = (s_light_beam_request *)record->payload;
        payload->a = a;
        payload->b = b;
        payload->position = *position;
        payload->first = *first;
        payload->second = *second;
        payload->scale = scale;
        payload->width = width;
        payload->third = *third;
        vector3f delta;
        delta.i = position->x - g_render_view_storage.camera.position.x;
        delta.j = position->y - g_render_view_storage.camera.position.y;
        delta.k = position->z - g_render_view_storage.camera.position.z;
        record->type = 3;
        record->flags = 0;
        record->callback = light_beam_draw;
        real depth = g_render_view_storage.camera.forward.k * delta.k;
        depth += g_render_view_storage.camera.forward.j * delta.j;
        depth += g_render_view_storage.camera.forward.i * delta.i;
        record->depth = 0.0f - depth;
        record->position = *position;
    }
}


struct s_liquid_draw_request
{
    byte type, opacity;
    byte unknown02[2];
    long a, b, c;
    point3f position, endpoint;
    vector3f first, second;
};

// Queues a liquid effect, which liquid_draw draws, for sorted drawing. Without an endpoint it ends where it
// starts. The opacity from 0 to 1 is kept as a byte.
// @retail 0x429a0
void liquid_queue_draw(byte type, long a, long b, long c, point3f const *position,
    point3f const *endpoint, vector3f const *first, vector3f const *second, real opacity)
{
    s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_new();
    if (record)
    {
        s_liquid_draw_request *payload = (s_liquid_draw_request *)record->payload;
        payload->type = type;
        payload->a = a;
        payload->b = b;
        payload->c = c;
        payload->position = *position;
        payload->endpoint = *(endpoint ? endpoint : position);
        payload->first = *first;
        payload->second = *second;
        long value = (long)(opacity * 256.0f);
        long clamped;
        if (value < 0)
            clamped = 0;
        else
            clamped = value > 255 ? 255 : value;
        payload->opacity = (byte)clamped;
        vector3f delta;
        delta.i = position->x - g_render_view_storage.camera.position.x;
        delta.j = position->y - g_render_view_storage.camera.position.y;
        delta.k = position->z - g_render_view_storage.camera.position.z;
        record->type = 3;
        record->flags = 0;
        record->callback = liquid_draw;
        real depth = g_render_view_storage.camera.forward.k * delta.k;
        depth += g_render_view_storage.camera.forward.j * delta.j;
        depth += g_render_view_storage.camera.forward.i * delta.i;
        record->depth = 0.0f - depth;
        record->position = *position;
    }
}

struct s_vertex_buffer_view
{
    byte format, stride;
    byte unknown02[2];
    long offset;
    byte unknown08[8];
    long buffer;
};

PRIVATE __forceinline dword stream_register_mask(byte const *descriptor)
{
    dword mask = 0;
    signed char const *item = (signed char const *)descriptor + 1;
    while (*item != -1)
    {
        if (*item >= 0)
            mask |= 1 << *item;
        item += 2;
    }
    return mask;
}

// Sets the vertex streams of a geometry part and up to three extra streams. The second extra stream
// always uses layout 48. Returns true if the streams together supply every input in the mask.
// @retail 0x1c8c0
bool vertex_streams_set_for_geometry(byte const *definition, dword mask,
    s_vertex_buffer_view const *third, s_vertex_buffer_view const *second, s_vertex_buffer_view const *first)
{
    long count = 0;
    if (*(long const *)(definition + 0x38) > 0)
    {
      for (short i = 0; i < *(long const *)(definition + 0x38); ++i)
      {
        s_stream_description const *stream = (s_stream_description const *)(*(byte *const *)(definition + 0x3c) + i * 32);
        mask &= ~stream_register_mask(g_vertex_stream_descriptor_table[stream->format]);
        vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, stream->buffer, stream->stride, stream->offset, g_vertex_stream_descriptor_table[stream->format]);
        ++count;
      }
    }
    if (first)
    {
        vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, first->buffer, first->stride, first->offset, g_vertex_stream_descriptor_table[first->format]);
        mask &= ~stream_register_mask(g_vertex_stream_descriptor_table[first->format]);
        ++count;
    }
    if (second)
    {
        vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, second->buffer, second->stride, second->offset, g_vertex_stream_descriptor_table[48]);
        mask &= ~stream_register_mask(g_vertex_stream_descriptor_table[48]);
        ++count;
    }
    if (third)
    {
        vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, third->buffer, third->stride, third->offset, g_vertex_stream_descriptor_table[third->format]);
        mask &= ~stream_register_mask(g_vertex_stream_descriptor_table[third->format]);
        ++count;
    }
    if (count > 0)
        vertex_shader_apply(g_shader_storage.binding_cache);
    return mask == 0;
}

// Selects the alternate program index for part types 4 and 5. Returns true if the streams supply all
// the inputs required by the selected vertex program.
// @retail 0x1caa0
bool geometry_part_set_vertex_shader(long tag, byte const *selection, word const *kind, byte const *definition,
    s_vertex_buffer_view const *third, s_vertex_buffer_view const *second, s_vertex_buffer_view const *first)
{
    word type = *kind;
    long mode = *(word const *)(selection + 0x14);
    bool primary;
    switch (type)
    {
    case 1:
    case 2:
    case 3:
        primary = true;
        break;
    case 4:
    case 5:
        primary = false;
        break;
    default:
        primary = true;
        break;
    }
    signed char index = primary ? (signed char)selection[0x10] : (signed char)selection[0x11];
    long shader = vertex_shader_get_variant(mode, index, tag);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, tag, shader);
    dword mask = vertex_shader_get_input_mask(tag, shader);
    return vertex_streams_set_for_geometry(definition, mask, third, second, first);
}

long g_render_device_basic_created;
const dword g_render_device_default_capabilities[53] = {
    0x00000001, 0x00000000, 0x00020000, 0x00000000, 0x00000000, 0x80000007, 0x00000000, 0x007bbef0,
    0x00000cf2, 0x00377101, 0x000000ff, 0x00001fff, 0x00001fff, 0x000000ff, 0x00084208, 0x0007ec87,
    0x1f030700, 0x1f030700, 0x03030300, 0x00000017, 0x00000017, 0x0000001f, 0x00001000, 0x00001000,
    0x00000200, 0x00002000, 0x00000000, 0x00000004, 0x501502f9, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
};
dword g_render_device_capabilities[53];

// Creates a device with the default 640 by 480 settings; false if that fails.
// @retail 0x12490
bool render_device_create_basic()
{
    bool result = true;
    D3DPRESENT_PARAMETERS parameters;
    memset(&parameters, 0, sizeof(parameters));
    g_render_device_basic_created = 1;
    parameters.FullScreen_RefreshRateInHz = (short)g_video_refresh_rate;
    parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    parameters.Windowed = false;
    parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
    parameters.EnableAutoDepthStencil = true;
    parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
    parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
    parameters.BackBufferWidth = 640;
    parameters.BackBufferHeight = 480;
    parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (g_video_widescreen_enabled)
        parameters.Flags |= D3DPRESENTFLAG_WIDESCREEN;
    if (g_video_progressive_enabled)
        parameters.Flags |= D3DPRESENTFLAG_PROGRESSIVE;
    Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_render_device);
    if (!g_render_device)
    {
        g_render_device = NULL;
        result = false;
    }
    else
        memcpy(g_render_device_capabilities, g_render_device_default_capabilities, sizeof(g_render_device_capabilities));
    return result;
}

struct s_bitmap_element;
long bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap);

// Fills in a bitmap that describes a device surface and its pixels; false for an unknown format.
// @retail 0x1d2f0
bool __stdcall bitmap_from_surface(D3DSurface *surface, byte *bitmap)
{
    volatile bool result = true;
    D3DSURFACE_DESC description;
    D3DSurface_GetDesc(surface, &description);
    memset(bitmap, 0, 0x74);
    *(dword *)bitmap = 0x6269746d;
    *(short *)(bitmap + 4) = (short)description.Width;
    *(short *)(bitmap + 6) = (short)description.Height;
    bitmap[8] = 1;
    *(short *)(bitmap + 0xa) = 0;
    bool linear;
    long format;
    bitmap_format_from_surface_format(description.Format, false, &format, &linear);
    if (format == NONE)
        return false;
    *(short *)(bitmap + 0xc) = (short)format;
    if (!linear)
        *(word *)(bitmap + 0xe) |= 1;
    else
        *(word *)(bitmap + 0xe) |= 0x10;
    if ((short)format >= 14 && (short)format <= 16)
        *(word *)(bitmap + 0xe) |= 2;
    if ((short)format == 18)
        *(word *)(bitmap + 0xe) |= 4;
    *(short *)(bitmap + 0x14) = 1;
    D3DLOCKED_RECT locked;
    D3DSurface_LockRect(surface, &locked, NULL, D3DLOCK_NOOVERWRITE);
    *(void **)(bitmap + 0x54) = locked.pBits;
    *(long *)(bitmap + 0x34) = bitmap_count_bytes_all_levels((s_bitmap_element const *)bitmap);
    return result;
}

D3DSurface g_render_shadow_map_color_surface;

// Creates the two 64 by 64 textures that lens flare glows are drawn and blurred in, and sets up the color
// surface that is bound along with the shadow map.
// @retail 0x14850
bool small_render_targets_create()
{
    bool result = true;
    texture_create_2d(11, 0, 64, 64, 0, 1, &g_surface_resource_pairs.pairs[0].texture);
    g_surface_resource_pairs.pairs[0].surface = D3DTexture_GetSurfaceLevel2(g_surface_resource_pairs.pairs[0].texture, 0);
    texture_create_2d(11, 0, 64, 64, 0, 1, &g_surface_resource_pairs.pairs[1].texture);
    g_surface_resource_pairs.pairs[1].surface = D3DTexture_GetSurfaceLevel2(g_surface_resource_pairs.pairs[1].texture, 0);
    if (!g_surface_resource_pairs.pairs[0].texture || !g_surface_resource_pairs.pairs[0].surface || !g_surface_resource_pairs.pairs[1].texture || !g_surface_resource_pairs.pairs[1].surface)
        result = false;
    g_render_shadow_map_color_surface.Common = 0x50001;
    g_render_shadow_map_color_surface.Data = 0;
    g_render_shadow_map_color_surface.Lock = 0;
    g_render_shadow_map_color_surface.Format = 0x11229;
    g_render_shadow_map_color_surface.Size = 0x1f1ff1ff;
    g_render_shadow_map_color_surface.Parent = NULL;
    g_shadow_map_color_surface = &g_render_shadow_map_color_surface;
    return result;
}

struct short_rect_pair
{
    struct { short v0, v1, v2, v3; } a, b;
};
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;

s_runtime_device_configuration g_runtime_device_configuration;
long g_render_flicker_filter_level = NONE, g_render_soft_display_filter_state = NONE;
bool g_frame_buffers_need_rebuild;

// Stores the display settings and creates the device with them, or resets the one there is.
// @retail 0x128c0
bool render_device_configure(s_render_device_settings const *settings)
{
    memcpy(&g_runtime_device_configuration, settings, sizeof(g_runtime_device_configuration));
    bool result = true;
    D3DPRESENT_PARAMETERS parameters;
    memset(&parameters, 0, sizeof(parameters));
    parameters.AutoDepthStencilFormat = (D3DFORMAT)(D3DFMT_D24S8 + ((byte)g_runtime_device_configuration.flags ? 1 : 0));
    parameters.Windowed = false;
    parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    parameters.EnableAutoDepthStencil = true;
    parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
    parameters.BackBufferWidth = g_render_display_setup.screen_rectangles.a.v3 - g_render_display_setup.screen_rectangles.a.v1;
    parameters.BackBufferHeight = g_render_display_setup.screen_rectangles.a.v2 - g_render_display_setup.screen_rectangles.a.v0;
    switch (g_runtime_device_configuration.interval)
    {
    case 0:
        parameters.SwapEffect = D3DSWAPEFFECT_FLIP;
        parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
        break;
    case 1:
        parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameters.FullScreen_PresentationInterval = 1 + ((byte)(g_runtime_device_configuration.flags >> 8) != 0 ? 0x80000000 : 0);
        break;
    case 2:
        parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameters.FullScreen_PresentationInterval = 2 + ((byte)(g_runtime_device_configuration.flags >> 8) != 0 ? 0x80000000 : 0);
        break;
    default:
        parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
        g_runtime_device_configuration.interval = 1;
        parameters.FullScreen_PresentationInterval = 0;
        break;
    }
    parameters.FullScreen_RefreshRateInHz = (short)g_video_refresh_rate;
    if (!g_render_device)
        Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_render_device);
    else
        D3DDevice_Reset(&parameters);
    if (!g_render_device)
    {
        result = false;
        g_render_device = NULL;
    }
    else
    {
        memcpy(g_render_device_capabilities, g_render_device_default_capabilities, sizeof(g_render_device_capabilities));
        if (g_runtime_device_configuration.quality < 0 || g_runtime_device_configuration.quality > 5)
            g_runtime_device_configuration.quality = 3;
        g_render_flicker_filter_level = NONE;
        g_render_soft_display_filter_state = NONE;
        g_frame_buffers_need_rebuild = true;
    }
    return result;
}
namespace D3D {
    void __stdcall BlockOnResource(D3DResource *resource);
    namespace PixelJar {
    void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
        byte **bits, dword *pitch, dword *width, dword *height, dword *slice);
    }
}



// Copies the overlay's gray image, with its brightness, straight into the back buffer.
// @retail 0x13d80
void screen_overlay_draw()
{
    if (g_screen_overlay_pixels && g_screen_overlay_bounds.left >= 0 && g_screen_overlay_bounds.top >= 0 && g_screen_overlay_bounds.right <= 640 && g_screen_overlay_bounds.bottom <= 480)
    {
        D3DSurface *surface = D3DDevice_GetBackBuffer2(0);
        D3DSURFACE_DESC description;
        D3DSurface_GetDesc(surface, &description);
        if (description.Size == description.Width * description.Height * 4)
        {
            byte *bits;
            dword pitch, width, height, slice;
            D3D::BlockOnResource(surface);
            D3D::PixelJar::FindSurfaceWithinTexture(surface, (D3DCUBEMAP_FACES)0, 0,
                &bits, &pitch, &width, &height, &slice);
            bits = (byte *)((dword)bits | 0xf0000000);
            if (bits)
            {
                long columns = g_screen_overlay_bounds.right - g_screen_overlay_bounds.left;
                long rows = g_screen_overlay_bounds.bottom - g_screen_overlay_bounds.top;
                for (long y = 0; y < rows; ++y)
                {
                    for (long x = 0; x < columns; ++x)
                    {
                        long value = ((byte const *)g_screen_overlay_pixels)[y * columns + x] * g_screen_overlay_brightness;
                        byte level = (byte)(value < 0 ? 0 : value > 255 ? 255 : value);
                        ((dword *)(bits + (g_screen_overlay_bounds.top + y) * pitch))[g_screen_overlay_bounds.left + x] =
                            (((((dword)level << 8) | level) << 8 | level) << 8) | level;
                    }
                }
            }
            D3DSurface_UnlockRect(surface);
        }
        D3DResource_Release(surface);
    }
}

extern D3DResource *g_placeholder_flat_texture, *g_placeholder_volume_texture, *g_placeholder_cube_texture;

// Creates flat, volume and cube textures with four texels per side and alternating colors in memory.
// @retail 0x1d0e0
bool placeholder_textures_create()
{
    bool result = texture_create_2d(9, 0, 4, 4, 0, 0, (D3DTexture **)&g_placeholder_flat_texture) &&
        texture_build_volume(0, 9, 4, 4, 4, 0, (D3DVolumeTexture **)&g_placeholder_volume_texture) &&
        texture_build_cubemap(4, 9, 0, 0, (D3DCubeTexture **)&g_placeholder_cube_texture);
    if (result)
    {
        if (!g_placeholder_flat_texture || !g_placeholder_volume_texture || !g_placeholder_cube_texture)
            result = false;
        else
        {
            word colors[2] = { 0x0f00, 0xf0f0 };
            D3DLOCKED_RECT rectangle;
            D3DTexture_LockRect((D3DTexture *)g_placeholder_flat_texture, 0, &rectangle, NULL, 0);
            long i = 0;
            word *i_out = (word *)rectangle.pBits;
            for (long i_remaining = 16; i_remaining; --i_remaining)
            {
                *i_out = colors[i & 1];
                ++i;
                ++i_out;
            }
            D3DTexture_UnlockRect((D3DTexture *)g_placeholder_flat_texture, 0);
            D3DLOCKED_BOX box;
            D3DVolumeTexture_LockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0, &box, NULL, 0);
            long j = 0;
            word *j_out = (word *)box.pBits;
            for (long j_remaining = 64; j_remaining; --j_remaining)
            {
                *j_out = colors[j & 1];
                ++j;
                ++j_out;
            }
            D3DVolumeTexture_UnlockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0);
            long face = 0;
            for (long faces_left = 6; faces_left; --faces_left)
            {
                D3DCubeTexture_LockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0, &rectangle, NULL, 0);
                long k = 0;
                word *k_out = (word *)rectangle.pBits;
                for (long k_remaining = 16; k_remaining; --k_remaining)
                {
                    *k_out = colors[k & 1];
                    ++k;
                    ++k_out;
                }
                D3DCubeTexture_UnlockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0);
                ++face;
            }
        }
    }
    return result;
}

extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern long g_immediate_primitive_type;
extern bool g_immediate_draw_active;
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

// Sets the states to draw untextured shapes in the world with vertex colors, opaque or blended.
// @retail 0x1e930
void __stdcall immediate_draw_begin_world(long opaque)
{
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0;
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 4;
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device_state_write_cached(D3DRS_ZENABLE, 2);
    device_state_write_cached(D3DRS_ZBIAS, 8);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    if ((byte)opaque)
    {
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 1);
    }
    else
    {
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1400;
    }
    select_shader_slot_default(2);
    vertex_shader_apply(g_shader_storage.binding_cache);
    combiner_program_set(&g_render_pixel_shader_definition);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    texture_stages_apply();
    g_immediate_primitive_type = 0;
    g_immediate_draw_active = true;
}

bool g_render_projection_depth_scaled;

// Computes the view projection matrix, shrunk to 0.15 when scaled so that what is drawn counts as nearer.
// Stores it in output if given; else uploads it, but only when scaled differs from the last upload.
// @retail 0x12d50
void render_projection_set_constants(bool scaled, real const *projection, real *output)
{
    real constants[16];
    D3DDevice_SetDepthClipPlanes((scaled ? 0.15f : 1.0f) * g_render_near_depth, g_render_far_depth,
        D3DSDCP_SET_VERTEXPROGRAM_PLANES);
    real const *matrix = projection ? projection : g_frame_storage.projection;
    if (!output)
        output = constants;
    real scale = 16777215.0f / g_frame_storage.camera.far_distance;
    real const (*axes)[3] = (real const (*)[3])(matrix + 1);
    real const (*clip)[4] = (real const (*)[4])(matrix + 30);
    long k = 0;
    for (long i = 0; i < 4; ++i)
    {
        for (long j = 0; j < 4; ++j)
        {
            output[k++] = (axes[j][0] * clip[0][i] +
                axes[j][1] * clip[1][i] +
                axes[j][2] * clip[2][i]) * scale;
        }
        output[k - 1] += clip[3][i] * scale;
    }
    if (scaled)
        for (long j = 0; j < 16; ++j)
            output[j] *= 0.15f;
    if (output == constants && scaled != g_render_projection_depth_scaled)
    {
        D3DDevice_SetVertexShaderConstant(-96, output, 4);
        g_render_projection_depth_scaled = scaled;
    }
}

// Gets the back buffers and the depth buffer and makes the textures that read from them.
// @retail 0x14600
bool frame_buffers_create()
{
    bool result = true;
    D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_frame_buffer_surfaces[0]);
    D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &g_frame_buffer_surfaces[1]);
    D3DDevice_GetDepthStencilSurface(&g_frame_buffer_depth_surface);
    if (g_frame_buffer_surfaces[0] && g_frame_buffer_surfaces[1] && g_frame_buffer_depth_surface)
    {
        void *memory = VirtualAlloc(NULL, 20, 0x101000, PAGE_READWRITE);
        if (!memory) GetLastError();
        g_frame_buffer_textures[0] = (D3DTexture *)memory;
        memory = VirtualAlloc(NULL, 20, 0x101000, PAGE_READWRITE);
        if (!memory) GetLastError();
        g_frame_buffer_textures[1] = (D3DTexture *)memory;
        if (g_frame_buffer_textures[0] && g_frame_buffer_textures[1])
        {
            for (short i = 0; i < 2; ++i)
            {
                D3DTexture *texture = g_frame_buffer_textures[i];
                texture->Common = 0x40001;
                texture->Data = g_frame_buffer_surfaces[i]->Data;
                texture->Lock = 0;
                texture->Size = 0x271df27f;
                texture->Format = 0x11229;
            }
        }
        else
            result = false;
    }
    else
        result = false;
    void *memory = VirtualAlloc(NULL, 24, 0x101000, PAGE_READWRITE);
    if (!memory) GetLastError();
    g_frame_buffer_depth_color_surface = (D3DSurface *)memory;
    if (g_frame_buffer_depth_color_surface)
    {
        *g_frame_buffer_depth_color_surface = *g_frame_buffer_surfaces[0];
        g_frame_buffer_depth_color_surface->Data = g_frame_buffer_depth_surface->Data;
    }
    else
        result = false;
    memory = VirtualAlloc(NULL, 20, 0x101000, PAGE_READWRITE);
    if (!memory) GetLastError();
    g_frame_buffer_depth_texture = (D3DTexture *)memory;
    if (g_frame_buffer_depth_texture)
    {
        g_frame_buffer_depth_texture->Common = 0x40001;
        g_frame_buffer_depth_texture->Data = g_frame_buffer_depth_surface->Data;
        g_frame_buffer_depth_texture->Lock = 0;
        g_frame_buffer_depth_texture->Size = 0x271df27f;
        g_frame_buffer_depth_texture->Format = 0x11229;
    }
    else
        result = false;
    memory = VirtualAlloc(NULL, 20, 0x101000, PAGE_READWRITE);
    if (!memory) GetLastError();
    g_frame_buffer_depth_alternate_texture = (D3DTexture *)memory;
    if (g_frame_buffer_depth_alternate_texture)
    {
        g_frame_buffer_depth_alternate_texture->Common = 0x40001;
        g_frame_buffer_depth_alternate_texture->Data = g_frame_buffer_depth_surface->Data;
        g_frame_buffer_depth_alternate_texture->Lock = 0;
        g_frame_buffer_depth_alternate_texture->Size = 0x271df27f;
        g_frame_buffer_depth_alternate_texture->Format = 0x13f29;
    }
    else
        result = false;
    return result;
}

// Sets the states to draw untextured shapes in screen coordinates with vertex colors.
// @retail 0x1eb00
void immediate_draw_begin_screen()
{
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    select_shader_slot_default(13);
    vertex_shader_apply(g_shader_storage.binding_cache);
    short width = g_frame_storage.right - g_frame_storage.left;
    short height = g_frame_storage.bottom - g_frame_storage.top;
    real constants[20] = {
        2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
        0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
        0.0f, 0.0f, 0.0f, 0.5f,
        0.0f, 0.0f, 0.0f, 1.0f,
        1.0f, 1.0f, 0.0f, 1.0f
    };
    D3DDevice_SetVertexShaderConstant(81, constants, 5);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0;
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 4;
    apply_pixel_shader_program(&g_render_pixel_shader_definition);
    texture_stages_apply();
    g_immediate_primitive_type = 0;
    g_immediate_draw_active = true;
}

// Sets the states to draw blended rectangles of one color in screen coordinates.
// @retail 0x36580
void solid_rectangle_begin()
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    short width = g_frame_storage.right - g_frame_storage.left;
    short height = g_frame_storage.bottom - g_frame_storage.top;
    real constants[20] = {
        2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
        0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
        0.0f, 0.0f, 0.0f, 0.5f,
        0.0f, 0.0f, 0.0f, 1.0f,
        1.0f, 1.0f, 0.0f, 1.0f
    };
    real extra[24];
    memset(extra, 0, sizeof(extra));
    D3DDevice_SetVertexShaderConstant(81, constants, 5);

    D3DDevice_SetVertexShaderConstant(86, extra, 6);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
    g_render_pixel_shader_definition.PSTextureModes = 0;
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x20040000;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x20140000;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    apply_pixel_shader_program(&g_render_pixel_shader_definition);
    vertex_shader_select_built_in(0);
}


extern byte g_immediate_draw_interrupted;

// Sets the states for untextured drawing again if a textured quad interrupted it.
// @retail 0x36560
void immediate_draw_resume()
{
    if (g_immediate_draw_interrupted)
    {
        immediate_draw_begin_world(1);
        g_immediate_draw_interrupted = 0;
    }
}

__declspec(noinline) bool render_device_show_blank_frame();

// Reads the video settings, creates a device, shows one empty frame and releases the device.
// @retail 0x12420
bool render_device_show_blank_frame()
{
    video_settings_read();
    bool result = render_device_create_basic();
    if (result)
    {
        D3DDevice_Swap(0);
        if (g_render_device)
        {
            ((D3DDevice *)g_render_device)->Release();
            g_render_device = NULL;
        }
    }
    return result;
}



extern byte g_transparent_objects_rendering, g_first_person_rendering;
void render_state_set_stencil_mode(short mode);

void water_set_ripple_matrices(byte const *state);
void water_set_vertex_constants(real const *state);

// Blurs a 64 by 64 target into another and back several times; returns the one with the result.
// @retail 0x467c0
short __stdcall lens_flare_blur_mask(short first, short second, short count)
{
    if (count > 0)
    {
        device_state_write_cached(D3DRS_CULLMODE, 0x901);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 0x304);
        device_state_write_cached(D3DRS_DESTBLEND, 0);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_ZENABLE, 0);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        select_shader_slot_default(1);
        vertex_shader_apply(g_shader_storage.binding_cache);
        real constants[32] = {
            1.0f,0.0f,0.0f,-0.0078125f, 0.0f,1.0f,0.0f,-0.0078125f,
            1.0f,0.0f,0.0f,0.0078125f, 0.0f,1.0f,0.0f,0.0078125f,
            1.0f,0.0f,0.0f,-0.0078125f, 0.0f,1.0f,0.0f,0.0078125f,
            1.0f,0.0f,0.0f,0.0078125f, 0.0f,1.0f,0.0f,-0.0078125f
        };
        D3DDevice_SetVertexShaderConstant(-78, constants, 8);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc00;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc00;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
        g_render_pixel_shader_definition.PSTextureModes = 0x8421;
        g_render_pixel_shader_definition.PSCombinerCount = 2;
        g_render_pixel_shader_definition.PSConstant0[0] = 0xff000000;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x08a009a0;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x0aa00ba0;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0x1c110c11;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
        apply_pixel_shader_program(&g_render_pixel_shader_definition);
        for (short i = 0; i < count; ++i)
        {
            short source = i & 1 ? second : first;
            short target = i & 1 ? first : second;
            for (short stage = 0; stage < 4; ++stage)
            {
                texture_stage_bind_render_target(stage, source);
                sampler_state_write(stage, D3DTSS_ADDRESSU, 4);
                sampler_state_write(stage, D3DTSS_ADDRESSV, 4);
                sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
                sampler_state_write(stage, D3DTSS_MINFILTER, 2);
                sampler_state_write(stage, D3DTSS_MIPFILTER, 1);
                sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
                sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
                sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
                sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
                sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
            }
            surface_select_with_viewport(target, 0, false);
            g_render_pixel_shader_definition.PSConstant0[0] = (i > 0 ? 0x7fu : 0xffu) << 24;
            apply_pixel_shader_program(&g_render_pixel_shader_definition);
            texture_stages_apply();
            D3DDevice_Begin(D3DPT_TRIANGLEFAN);
            D3DDevice_SetVertexData2s(3, 0, 0);
            D3DDevice_SetVertexData4f(0, 0.53125f, 0.53125f, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2s(3, 1, 0);
            D3DDevice_SetVertexData4f(0, 64.53125f, 0.53125f, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2s(3, 1, 1);
            D3DDevice_SetVertexData4f(0, 64.53125f, 64.53125f, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2s(3, 0, 1);
            D3DDevice_SetVertexData4f(0, 0.53125f, 64.53125f, 16777215.0f, 16777215.0f);
            D3DDevice_End();
        }
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    }
    return count & 1 ? second : first;
}

// Sets opacity, depth scale and stencil as needed for a visible entry. If setup is true and the level
// section has water data, also uploads the ripple matrices and water constants.
// @retail 0x4d640
void __stdcall visible_entry_begin_draw(short index, long mode, bool setup)
{
    /* Written this way to match the original's code. */
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[*(short const volatile *)&index];
    if (entry->draw_context[10] != 0xff)
    {
        real opacity = (real)entry->draw_context[10] * (1.0f / 255.0f);
        if (!(fabs(g_stipple_opacity - opacity) < 0.0001f))
        {
            D3DDevice_SetStipple(opacity_mask_for_value(opacity));
            g_stipple_opacity = opacity;
        }
    }
    if (entry->render_flags & 0x800)
        render_projection_set_constants(true, NULL, NULL);
    if (mode == 1 || mode == 3)
    {
        if (g_transparent_objects_rendering || g_first_person_rendering)
            render_state_set_stencil_mode(0);
        else if (entry->render_flags & 0x4000)
            render_state_set_stencil_mode(2);
    }
    if (setup)
    {
        byte *structure = (byte *)g_loaded_level_section;
        if (*(long *)(structure + 0x214) > 0)
        {
            byte *state = *(byte **)(structure + 0x218);
            water_set_ripple_matrices(state);
            water_set_vertex_constants((real const *)state);
        }
    }
}

// Sets opacity, depth scale and stencil back after a visible entry was drawn.
// @retail 0x4d720
void visible_entry_end_draw(short index, long mode, bool texture_applied)
{
    /* Written this way to match the original's code. */
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[*(short const volatile *)&index];
    if (entry->draw_context[10] != 0xff)
        apply_stipple_opacity(1.0f);
    if (entry->render_flags & 0x800)
        render_projection_set_constants(false, NULL, NULL);
    if ((mode == 1 || mode == 3) && ((entry->render_flags & 0x4000) || g_transparent_objects_rendering || g_first_person_rendering))
        render_state_set_stencil_mode(1);
}



#include "visibility_slot.h"
typedef long (__stdcall *visibility_draw_callback)(s_slot *slot, byte *data);
void __stdcall visibility_slots_draw(long player, dword mask, long const *indices, long count, bool query, visibility_draw_callback draw);
struct s_lens_flare_record;
void lens_flare_record_unpack(s_lens_flare_record const *record, long *tag, point3f *position,
    vector3f *direction, color3f *color, real *alpha, real *amount, real *scale);
long __stdcall lens_flare_draw_test_quad(s_slot *slot, s_lens_flare_record const *record);

// Draws the quad that tests whether a lens flare is visible and returns its area in pixels.
// @retail 0x2e540
long __stdcall lens_flare_draw_test_quad(s_slot *slot, s_lens_flare_record const *record)
{
    long result = 0;
    long tag;
    point3f position;
    vector3f offset;
    real scale;
    lens_flare_record_unpack(record, &tag, &position, &offset, NULL, NULL, NULL, &scale);
    if (tag != NONE)
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (!(definition[0x28] & 2))
        {
            real radius = *(real *)(definition + 0x10) * scale;
            if ((*(dword *)slot & 0x38) == 0x20)
            {
                real sizes[7] = { 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f, 0.015625f };
                radius *= sizes[*(short *)(definition + 0x16)];
            }
            switch (*(short *)(definition + 0x14))
            {
            case 0:
                point_offset_along_vector(&position, &g_render_view_storage.camera.forward, -radius, &position);
                break;
            case 1:
                point_offset_along_vector(&position, &offset, radius * 1.4142135381698608f, &position);
                break;
            }
            real screen[4], extent[2];
            if (render_project_sphere_to_screen(&position, radius, screen, extent))
            {
                if (extent[0] < 2.0f) extent[0] = 2.0f;
                else if (extent[0] > 128.0f) extent[0] = 128.0f;
                if (extent[1] < 2.0f) extent[1] = 2.0f;
                else if (extent[1] > 128.0f) extent[1] = 128.0f;
                box2f bounds;
                bounds.x0 = floorf(screen[0] - extent[0]);
                bounds.y0 = floorf(screen[1] - extent[1]);
                bounds.x1 = floorf(screen[0] + extent[0]);
                bounds.y1 = floorf(screen[1] + extent[1]);
                real area = (bounds.y1 - bounds.y0) * (bounds.x1 - bounds.x0);
                if (area > 0.0f && area <= 2147483648.0f)
                {
                    if (screen[2] < 0.0f) screen[2] = 0.0f;
                    else if (screen[2] > 16777215.0f) screen[2] = 16777215.0f;
                    if (screen[3] < 0.0f) screen[3] = 0.0f;
                    else if (screen[3] > 16777215.0f) screen[3] = 16777215.0f;
                    D3DDevice::Begin(D3DPT_TRIANGLEFAN);
                    D3DDevice::SetVertexData4f(0, bounds.x0, bounds.y0, screen[2], screen[3]);
                    D3DDevice::SetVertexData4f(0, bounds.x1, bounds.y0, screen[2], screen[3]);
                    D3DDevice::SetVertexData4f(0, bounds.x1, bounds.y1, screen[2], screen[3]);
                    D3DDevice::SetVertexData4f(0, bounds.x0, bounds.y1, screen[2], screen[3]);
                    D3DDevice::End();
                    result = (long)area;
                }
            }
        }
    }
    return result;
}

// Disables color and depth writes for lens flare visibility tests. Frame modes 4 through 7 skip the tests.
// @retail 0x2dd30
void lens_flares_test_visibility()
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    surface_select_with_viewport(g_frame_storage.mode, 0, true);
    render_state_set_stencil_mode(0);
    apply_stipple_opacity(1.0f);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 2);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
    g_texture_stage_storage.textures[1][0] = NULL;
    g_texture_stage_storage.textures[1][1] = NULL;
    g_texture_stage_storage.textures[1][2] = NULL;
    g_texture_stage_storage.textures[1][3] = NULL;
    texture_stages_apply();
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
    apply_pixel_shader_program(&g_render_pixel_shader_definition);
    select_shader_slot_default(10);
    vertex_shader_apply(g_shader_storage.binding_cache);
    if (g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7)
        visibility_slots_draw(g_render_view_storage.view_context.player_index, 0x1f, NULL, 0, true, (visibility_draw_callback)lens_flare_draw_test_quad);
}

short bitmap_format_bit_count(short format);
void *bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short x, short y);

// Before drawing the overlay and swapping buffers, optionally copies pixels to a bitmap of format 10 or 11
// with no mipmaps. A nonzero low byte of front_value selects the depth buffer instead of the back buffer.
// @retail 0x13f10
void back_buffer_swap(long bitmap_value, long front_value)
{
    byte *bitmap = (byte *)bitmap_value;
    if (bitmap && *(void **)(bitmap + 0x54))
    {
        short_rectangle2d bounds = *(short_rectangle2d const *)&g_render_display_setup.screen_rectangles.a;
        bounds.right = bounds.right > bounds.left + *(short *)(bitmap + 4) ?
            bounds.left + *(short *)(bitmap + 4) : bounds.right;
        bounds.bottom = bounds.bottom > bounds.top + *(short *)(bitmap + 6) ?
            bounds.top + *(short *)(bitmap + 6) : bounds.bottom;
        long width = bounds.right - bounds.left;
        long height = bounds.bottom - bounds.top;
        if ((*(short *)(bitmap + 0xc) == 11 || *(short *)(bitmap + 0xc) == 10) && *(short *)(bitmap + 0x14) == 0)
        {
            D3DSurface *surface;
            if ((byte)front_value != 0)
                D3DDevice_GetDepthStencilSurface(&surface);
            else
                D3DDevice::GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &surface);
            D3DSURFACE_DESC description;
            D3DSurface_GetDesc(surface, &description);
            if (description.Size == description.Width * description.Height * 4)
            {
                D3DLOCKED_RECT locked;
                D3DSurface_LockRect(surface, &locked, NULL, 0);
                byte *source = (byte *)((dword)locked.pBits | 0xf0000000);
                if (source)
                {
                    long size = bitmap_format_bit_count(*(short *)(bitmap + 0xc)) * width / 8;
                    for (long y = 0; y < height; ++y)
                        memcpy(bitmap_locate_pixel((s_bitmap_element *)bitmap, 0, 0, (short)y), source + y * locked.Pitch, size);
                }
            }
            if (surface) D3DResource_Release(surface);
        }
    }
    screen_overlay_draw();
    D3DDevice_SetBackBufferScale(1.0f, 1.0f);
    D3DDevice_Swap(0);
    D3DDevice_SetBackBufferScale(1.0f, 1.0f);
    if (g_render_flicker_filter_level != g_runtime_device_configuration.quality || g_render_soft_display_filter_state != (byte)g_runtime_device_configuration.extra)
    {
        D3DDevice_SetFlickerFilter(g_runtime_device_configuration.quality);
        D3DDevice_SetSoftDisplayFilter((byte)g_runtime_device_configuration.extra);
        g_render_flicker_filter_level = g_runtime_device_configuration.quality;
        g_render_soft_display_filter_state = (byte)g_runtime_device_configuration.extra;
    }
    ++g_render_frame_count;
}



// Uploads the view's projection, the camera's axes and position, and the scale and offset from the view to
// pixels. Mode 2 draws into a target of 128 by 128 pixels instead of the camera's bounds.
// @retail 0x12fa0
void render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode)
{
    real width = (real)(*(short const *)(camera + 0x36) - *(short const *)(camera + 0x32));
    real height = (real)(*(short const *)(camera + 0x34) - *(short const *)(camera + 0x30));
    real left = (real)*(short const *)(camera + 0x32);
    real top = (real)*(short const *)(camera + 0x30);
    real scale;
    if (scaled && !g_object_camera_replaces_view)
    {
        scale = g_render_viewport_scale < 0.0625f ? 0.0625f : g_render_viewport_scale > 1.0f ? 1.0f : g_render_viewport_scale;
    }
    else scale = 1.0f;
    real bias = 0.03125f;
    if (mode == 2)
    {
        height = width = 128.0f;
        top = left = 0.0f;
        scale = 1.0f;
        bias = 0.0f;
    }
    real constants[48];
    render_projection_set_constants(false, projection, constants);
    constants[16] = projection[14];
    constants[17] = projection[15];
    constants[18] = projection[16];
    constants[19] = 1.0f;
    constants[20] = projection[17];
    constants[21] = projection[18];
    constants[22] = projection[19];
    constants[23] = 0.5f;
    constants[24] = projection[20];
    constants[25] = projection[21];
    constants[33] = 0.0f;
    constants[26] = projection[22];
    constants[27] = 2.0f;
    constants[28] = ((real const *)camera)[0];
    constants[29] = ((real const *)camera)[1];
    constants[30] = ((real const *)camera)[2];
    constants[31] = 767.8125f;
    real half_width = width * 0.5f;
    constants[32] = half_width * scale;
    constants[34] = 0.0f;
    constants[35] = ((width + 1.0f) * 0.5f + left) * scale + bias;
    constants[36] = 0.0f;
    constants[37] = scale * (height * -0.5f);
    constants[38] = 0.0f;
    constants[39] = ((height + 1.0f) * 0.5f + top) * scale + bias;
    constants[40] = half_width * scale;
    constants[41] = scale * (height * -0.5f);
    constants[42] = 16777215.0f;
    constants[43] = 0.0f;
    constants[44] = (half_width + left) * scale + 0.5f;
    constants[45] = (height * 0.5f + top) * scale + 0.5f;
    constants[46] = 0.0f;
    constants[47] = 0.0f;
    D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}


real *table_entry_data(long handle);
long breakable_surface_is_intact(long index, long bit);

#include "matrix_transform.h"
#include "visible_geometry_frustums.h"

struct s_model_section_lookup
{
    byte *definition;
    byte *section;
};

struct s_structure_geometry_instance
{
    transform4x3f transform;
    short definition_index;
    byte unknown36[6];
    point3f center;
    byte unknown48[0x10];
};

struct s_visible_part_info
{
    long material;
    point3f position;
    real radius;
    byte active;
    byte unknown15[3];
    plane3f plane;
    real priority;
};

typedef char assert_45ce0_instance_size[(sizeof(s_structure_geometry_instance) == 0x58) ? 1 : -1];
typedef char assert_45ce0_result_size[(sizeof(s_visible_part_info) == 0x2c) ? 1 : -1];

// Gets a visible part's material, its position and priority for sorting and, if it has one, its sort plane.
// Writes an s_visible_part_info to out. Returns false for missing geometry or a broken surface.
// @retail 0x45ce0
bool visible_part_get_sort_info(short index, byte *out, short part, short transform_index)
{
    s_visible_part_info *context = (s_visible_part_info *)out;
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
    byte *definition = visible_entry_geometry(index);
    bool visible = false;
    if (definition)
    {
        byte *record = *(byte **)(definition + 4) + part * 0x48;
        visible = true;
        context->radius = 0.0f;
        context->priority = *(real *)(record + 0x2c) > 0.0f ? *(real *)(record + 0x2c) : 1.0f;
        byte *material;
        if (entry->tag != NONE)
            material = *(byte **)(g_tag_instances[entry->tag & 0xffff].bytes + 0x64) + *(short *)(record + 4) * 32;
        else
        {
            material = *(byte **)((byte *)g_loaded_level_section + 0xa8) + *(short *)(record + 4) * 32;
            long instance = (entry->flags >> 18) & 0x7ff;
            long selected_instance = instance == 0x7ff ? NONE : instance;
            long bit = material[0x1c] == 0xff ? NONE : material[0x1c];
            // Written this way to match the original's code.
            union { long value; bool enabled; } test;
            test.value = breakable_surface_is_intact(selected_instance, bit);
            visible = test.enabled;
        }
        context->material = *(long *)(material + 0xc);
        context->active = false;
        if (visible)
        {
            if (entry->tag != NONE)
            {
                long section_index = (entry->flags >> 9) & 0x1ff;
                if (section_index != 0xff)
                {
                    s_model_section_lookup model;
                    model.definition = g_tag_instances[entry->tag & 0xffff].bytes;
                    model.section = *(byte **)(model.definition + 0x28) + section_index * 0x5c;
                    byte *transforms = (byte *)table_entry_data(entry->transform_table_handle);
                    short selected = *(short *)(model.section + 0x2c);
                    if (selected != NONE)
                    {
                        byte *transform;
                        if (model.definition[4] & 4)
                        {
                            selected = ((short *)(transforms + 4))[transform_index * 2];
                            transform = transforms + 0x44 + selected * 0x30;
                        }
                        else transform = transforms + 0x44 + selected * 0x30;
                        context->position.x = *(real *)(transform + 0xc);
                        context->position.y = *(real *)(transform + 0x1c);
                        context->position.z = *(real *)(transform + 0x2c);
                    }
                    else
                    {
                        context->position.x = *(real *)(transforms + 0x50);
                        context->position.y = *(real *)(transforms + 0x60);
                        context->position.z = *(real *)(transforms + 0x70);
                    }
                    if (entry->draw_context[11] & 15)
                        context->radius = ((entry->draw_context[11] & 15) - 5) * 0.001f;
                }
                else visible = false;
            }
            else if (entry->render_flags & 0x1000)
            {
                s_structure_geometry_instance const *instance = *(s_structure_geometry_instance const **)((byte *)g_loaded_level_section + 0x144)
                    + ((entry->flags >> 18) & 0x7ff);
                void *plane = transparent_plane_find(instance->definition_index, true, part);
                context->active = plane != NULL;
                if (context->active) context->plane = *(plane3f const *)plane;
                context->position = instance->center;
                if (context->active)
                {
                    // The normal is rotated in place: matrix_transform_vector reads all of it before it
                    // writes.
                    plane3f *output_plane = &context->plane;
                    plane3f const *input_plane = &context->plane;
                    matrix_transform_vector(&instance->transform, &input_plane->n, &output_plane->n);
                    real distance = input_plane->d * instance->transform.scale;
                    distance += instance->transform.position.z * output_plane->k;
                    distance += instance->transform.position.y * output_plane->j;
                    distance += instance->transform.position.x * output_plane->i;
                    output_plane->d = distance;
                }
            }
            else
            {
                void *plane = transparent_plane_find((short)((entry->flags >> 9) & 0x1ff), false, part);
                context->active = plane != NULL;
                if (context->active) context->plane = *(plane3f const *)plane;
                context->position = *(point3f *)(record + 0x10);
            }
        }
    }
    return visible;
}



__declspec(noinline) dword __cdecl pack_color4f(color4f const *color);

// Covers the view with a color in one of six blend modes, for a screen flash.
// @retail 0x40890
void screen_flash_draw(void)
{
	if (!g_frame_storage.flash_blend_mode) return;
	color4f color, inverse;
	color.alpha = g_frame_storage.flash_amount * g_frame_storage.flash_color.alpha;
	color.red = g_frame_storage.flash_amount * g_frame_storage.flash_color.red;
	color.green = g_frame_storage.flash_amount * g_frame_storage.flash_color.green;
	color.blue = g_frame_storage.flash_amount * g_frame_storage.flash_color.blue;
	inverse.alpha = color.alpha;
	inverse.red = (1.0f - g_frame_storage.flash_color.red) * g_frame_storage.flash_amount;
	inverse.green = (1.0f - g_frame_storage.flash_color.green) * g_frame_storage.flash_amount;
	inverse.blue = (1.0f - g_frame_storage.flash_color.blue) * g_frame_storage.flash_amount;
	dword packed = pack_color4f(&color);
	dword constant = pack_color4f(&inverse);
	device_state_write_cached(D3DRS_CULLMODE, 0x901);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
	dword flash_alpha_sources, rgb_inputs;
	switch (g_frame_storage.flash_blend_mode)
	{
	case 1:
		device_state_write_cached(D3DRS_SRCBLEND, 1);
		device_state_write_cached(D3DRS_DESTBLEND, 0x303);
		device_state_write_cached(D3DRS_BLENDOP, 0x8006);
		constant = packed;
		rgb_inputs = 0x1200000;
		flash_alpha_sources = 0x11200000;
		break;
	case 2:
		device_state_write_cached(D3DRS_SRCBLEND, 1);
		device_state_write_cached(D3DRS_DESTBLEND, 1);
		device_state_write_cached(D3DRS_BLENDOP, 0x800b);
		constant = packed;
		rgb_inputs = 0x1200000;
		flash_alpha_sources = 0x11200000;
		break;
	case 3:
		device_state_write_cached(D3DRS_SRCBLEND, 0x307);
		device_state_write_cached(D3DRS_DESTBLEND, 0x8002);
		device_state_write_cached(D3DRS_BLENDOP, 0x8008);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = 0x1201140;
		flash_alpha_sources = 0;
		break;
	case 4:
		device_state_write_cached(D3DRS_SRCBLEND, 0x307);
		device_state_write_cached(D3DRS_DESTBLEND, 0x8002);
		device_state_write_cached(D3DRS_BLENDOP, 0x8007);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = 0x1201120;
		flash_alpha_sources = 0;
		break;
	case 5:
		device_state_write_cached(D3DRS_SRCBLEND, 0x307);
		device_state_write_cached(D3DRS_DESTBLEND, 0x8002);
		device_state_write_cached(D3DRS_BLENDOP, 0x8006);
		device_state_write_cached(D3DRS_BLENDCOLOR, packed);
		constant = packed;
		rgb_inputs = 0x1411120;
		flash_alpha_sources = 0;
		break;
	case 6:
		device_state_write_cached(D3DRS_SRCBLEND, 1);
		device_state_write_cached(D3DRS_DESTBLEND, 0x8002);
		device_state_write_cached(D3DRS_BLENDOP, 0x8006);
		device_state_write_cached(D3DRS_BLENDCOLOR, constant);
		rgb_inputs = 0x11200000;
		flash_alpha_sources = 0;
		break;
	default:
		__assume(0);
	}
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZENABLE, 0);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	vertex_shader_select_global(13);
	vertex_shader_apply(g_shader_storage.binding_cache);
	short width = g_frame_storage.right - g_frame_storage.left;
	short height = g_frame_storage.bottom - g_frame_storage.top;
	real constants[20] = {
		2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
		0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
		0.0f, 0.0f, 0.0f, 0.5f,
		0.0f, 0.0f, 0.0f, 1.0f,
		0.0f, 0.0f, 0.0f, 1.0f
	};
	D3DDevice_SetVertexShaderConstant(81, constants, 5);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSAlphaInputs[0] = flash_alpha_sources;
	g_render_pixel_shader_definition.PSCombinerCount = 1;
	g_render_pixel_shader_definition.PSConstant0[0] = constant;
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc00;
	g_render_pixel_shader_definition.PSRGBInputs[0] = rgb_inputs;
	g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc00;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
	combiner_program_set(&g_render_pixel_shader_definition);
	width = g_frame_storage.right - g_frame_storage.left;
	height = g_frame_storage.bottom - g_frame_storage.top;
	texture_stages_apply();
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	D3DDevice_SetVertexData2s(0, 0, 0);
	D3DDevice_SetVertexData2s(0, width, 0);
	D3DDevice_SetVertexData2s(0, width, height);
	D3DDevice_SetVertexData2s(0, 0, height);
	D3DDevice_End();
}

bool render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);
void texture_stages_apply();

// Draws a rotated sprite at a given depth, with its screen position as texture coordinates.
// @retail 0x484b0
void __stdcall sprite_draw_at_depth(point3f const *point, real depth, real width, real height, real cosine, real sine, dword color)
{
    real screen[4], extent[2];
    if (width > 0.0f && height > 0.0f && render_project_sphere_to_screen(point, 1.0f, screen, extent))
    {
        real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
        real z = ((ratio * depth - g_render_clip_distances.lo * ratio) / depth) * 16777215.0f;
        if (z < 0.0f) z = 0.0f;
        else if (z > 16777215.0f) z = 16777215.0f;
        real w = (depth / g_render_clip_distances.hi) * 16777215.0f;
        if (w < 0.0f) w = 0.0f;
        else if (w > 16777215.0f) w = 16777215.0f;
        texture_stages_apply();
        D3DDevice::Begin(D3DPT_TRIANGLEFAN);
        D3DDevice::SetVertexDataColor(5, color);
        D3DDevice::SetVertexData2f(2, 1.0f, 0.0f);
        /* Width and height are half sizes. Rotation precedes conversion to pixels. */
        D3DDevice::SetVertexData2f(1, screen[0] + (width * cosine - height * sine) * extent[0],
            screen[1] - (width * sine + height * cosine) * extent[1]);
        D3DDevice::SetVertexData4f(0, screen[0] + (width * cosine - height * sine) * extent[0],
            screen[1] - (width * sine + height * cosine) * extent[1], z, w);
        D3DDevice::SetVertexData2f(2, 1.0f, 1.0f);
        D3DDevice::SetVertexData2f(1, screen[0] + (width * cosine + height * sine) * extent[0],
            screen[1] - (width * sine - height * cosine) * extent[1]);
        D3DDevice::SetVertexData4f(0, screen[0] + (width * cosine + height * sine) * extent[0],
            screen[1] - (width * sine - height * cosine) * extent[1], z, w);
        D3DDevice::SetVertexData2f(2, 0.0f, 1.0f);
        D3DDevice::SetVertexData2f(1, screen[0] - (width * cosine - height * sine) * extent[0],
            screen[1] + (width * sine + height * cosine) * extent[1]);
        D3DDevice::SetVertexData4f(0, screen[0] - (width * cosine - height * sine) * extent[0],
            screen[1] + (width * sine + height * cosine) * extent[1], z, w);
        D3DDevice::SetVertexData2f(2, 0.0f, 0.0f);
        D3DDevice::SetVertexData2f(1, screen[0] - (width * cosine + height * sine) * extent[0],
            screen[1] + (width * sine - height * cosine) * extent[1]);
        D3DDevice::SetVertexData4f(0, screen[0] - (width * cosine + height * sine) * extent[0],
            screen[1] + (width * sine - height * cosine) * extent[1], z, w);
        D3DDevice::End();
    }
}

// Draws a rotated sprite of a width and a height at a point in the world.
// @retail 0x480a0
void __stdcall sprite_draw(point3f const *point, real width, real height, real cosine, real sine, dword color)
{
    real screen[4], extent[2];
    if (width > 0.0f && height > 0.0f && render_project_sphere_to_screen(point, 1.0f, screen, extent))
    {
        texture_stages_apply();
        D3DDevice::Begin(D3DPT_TRIANGLEFAN);
        D3DDevice::SetVertexDataColor(9, color);
        /* Width and height are half sizes. Rotation precedes conversion to pixels. */
        D3DDevice::SetVertexData2s(3, 1, 0);
        D3DDevice::SetVertexData4f(0, screen[0] + (width * cosine - height * sine) * extent[0],
            screen[1] - (width * sine + height * cosine) * extent[1], screen[2], screen[3]);
        D3DDevice::SetVertexData2s(3, 1, 1);
        D3DDevice::SetVertexData4f(0, screen[0] + (width * cosine + height * sine) * extent[0],
            screen[1] - (width * sine - height * cosine) * extent[1], screen[2], screen[3]);
        D3DDevice::SetVertexData2s(3, 0, 1);
        D3DDevice::SetVertexData4f(0, screen[0] - (width * cosine - height * sine) * extent[0],
            screen[1] + (width * sine + height * cosine) * extent[1], screen[2], screen[3]);
        D3DDevice::SetVertexData2s(3, 0, 0);
        D3DDevice::SetVertexData4f(0, screen[0] - (width * cosine + height * sine) * extent[0],
            screen[1] + (width * sine - height * cosine) * extent[1], screen[2], screen[3]);
        D3DDevice::End();
    }
}

byte g_4b6291;

void __stdcall transparent_objects_render(void *payload);

/* Starts each item with a type 1 group and adds unused groups of any type whose screen bounds do not
   overlap those already selected. For sorting, the item uses the center of the group bounds in world
   space and the negated minimum depth. The callback transparent_objects_render draws the item. */
// @retail 0x420a0
void transparent_queue_add_merged_groups(void)
{
    long count = ((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count;
    dword used[1] = { 0 };
    long i = 0;
    if (count > 0)
    {
        do
        {
            s_transparent_depth_group const *entry = &((s_depth_groups_storage *)g_material_records_storage.positions.entries)->entries[i];
            if (entry->type == 1 && !(used[i >> 5] & (1 << (i & 31))))
            {
                s_transparent_draw_item *record = (s_transparent_draw_item *)cache_record_push();
                if (record)
                {
                    byte indices[32];
                    indices[0] = (byte)i;
                    long selected = 1;
                    record->type = 3;
                    record->flags = 0;
                    record->callback = transparent_objects_render;
                    real depth = entry->depth;
                    used[i >> 5] |= 1 << (i & 31);
                    point3f position = entry->position;
                    box3f bounds;
                    bounds.x0 = bounds.x1 = position.x;
                    bounds.y0 = bounds.y1 = position.y;
                    bounds.z0 = bounds.z1 = position.z;
                    long j = 0;
                    do
                    {
                        if (used[j >> 5] & (1 << (j & 31)))
                            continue;
                        s_transparent_depth_group const *candidate = &((s_depth_groups_storage *)g_material_records_storage.positions.entries)->entries[j];
                        point3f candidate_position = candidate->position;
                        box2f candidate_bounds = *(box2f const *)candidate->projected_rectangle;
                        bool overlaps = false;
                        for (long k = 0; k < selected; ++k)
                        {
                            s_transparent_depth_group const *other = &((s_depth_groups_storage *)g_material_records_storage.positions.entries)->entries[(signed char)indices[k]];
                            box2f previous = *(box2f const *)other->projected_rectangle;
                            if (candidate_bounds.x1 > previous.x0 && candidate_bounds.y1 > previous.y0 &&
                                previous.x1 > candidate_bounds.x0 && previous.y1 > candidate_bounds.y0)
                            {
                                overlaps = true;
                                break;
                            }
                        }
                        if (overlaps)
                            continue;
                        indices[selected++] = (byte)j;
                        used[j >> 5] |= 1 << (j & 31);
                        if (!(candidate_position.x > bounds.x0)) bounds.x0 = candidate_position.x;
                        if (!(candidate_position.y > bounds.y0)) bounds.y0 = candidate_position.y;
                        if (!(candidate_position.z > bounds.z0)) bounds.z0 = candidate_position.z;
                        if (candidate_position.x > bounds.x1) bounds.x1 = candidate_position.x;
                        if (candidate_position.y > bounds.y1) bounds.y1 = candidate_position.y;
                        if (candidate_position.z > bounds.z1) bounds.z1 = candidate_position.z;
                        real candidate_depth = candidate->depth;
                        if (depth > candidate_depth) depth = candidate_depth;
                    } while (++j < count);
                    record->payload[0] = (byte)selected;
                    memcpy(record->payload + 1, indices, selected);
                    record->depth = 0.0f - depth;
                    record->position.x = (bounds.x0 + bounds.x1) * 0.5f;
                    record->position.y = (bounds.y0 + bounds.y1) * 0.5f;
                    record->position.z = (bounds.z0 + bounds.z1) * 0.5f;
                }
            }
        } while (++i < count);
    }
}

#if !GAME_BUILD // in the game build these are entries of g_render_state_cache (render_state_cache.h)
 dword  g_render_state_depth_function, g_render_state_depth_write_enabled;
#endif
void immediate_vertex_set_color(real const *color);

// Flags 1, 2, 4 and 8 respectively draw both sides, test depth, write depth and suppress color writes.
// Mode 0 is untextured, 1 to 3 are opaque, 4 and 5 blend and the rest add. Modes 3, 5 and 8 multiply two
// textures. Flags 0x10 and 0x20 double and quadruple color respectively. Flags 0x40 and 0x80 do so for alpha.
// @retail 0x47930
void sprite_set_render_states(word flags, long format, long mode)
{
    device_state_write_cached(D3DRS_CULLMODE, (flags & 1) ? 0 : D3DCULL_CCW);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, (flags & 8) ? 0 : 0x10101);
    device_state_write_cached(D3DRS_ZENABLE, flags & 2);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device_state_write_cached(D3DRS_ZWRITEENABLE, (flags >> 2) & 1);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    apply_vertex_alpha(1.0f);
    immediate_vertex_set_color((real const *)g_color_argb_white);
    apply_stipple_opacity(1.0f);
    switch (format)
    {
    case 0:
        select_shader_slot_default(10);
        vertex_format_select_immediate(39);
        break;
    case 1:
        select_shader_slot_default(4);
        vertex_format_select_immediate(40);
        {
            real identity[12] = { 1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
            vertex_constants_apply(78, identity, 3);
        }
        break;
    case 2:
        select_shader_slot_default(10);
        vertex_format_select_immediate(39);
        break;
    default:
        __assume(0);
    }
    vertex_shader_apply(g_shader_storage.binding_cache);
    switch (mode)
    {
    case 0:
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSCombinerCount = 1;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x20;
        apply_pixel_shader_program(&g_render_pixel_shader_definition);
        break;
    default:
        if (mode == 1 || mode == 2 || mode == 3)
        {
            device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        }
        else if (mode == 4 || mode == 5)
        {
            device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
            device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        }
        else
        {
            device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
            device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_ONE);
            device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        }
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = (mode == 3 || mode == 5 || mode == 8) ? 0x21 : 1;
        if (mode == 7)
        {
            g_render_pixel_shader_definition.PSCombinerCount = 3;
            g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8080000;
            g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSRGBInputs[1] = 0xc0c0000;
            g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xd0;
            g_render_pixel_shader_definition.PSRGBInputs[2] = 0x4082415;
            g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x45;
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x50f0004;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0xc0d1400;
        }
        else if (mode == 3 || mode == 5 || mode == 8)
        {
            g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSCombinerCount = 2;
            g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8090000;
            g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18190000;
            g_render_pixel_shader_definition.PSRGBInputs[1] = 0x50c0000;
            if (flags & 0x20)
                g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x200d0;
            else if (flags & 0x10)
                g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x100d0;
            else
                g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xd0;
            g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x151c0000;
            if (flags & 0x80)
                g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0x200d0;
            else if (flags & 0x40)
                g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0x100d0;
            else
                g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xd0;
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xd;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1d00;
        }
        else if (mode == 2)
        {
            g_render_pixel_shader_definition.PSCombinerCount = 1;
            g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x15180000;
            g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 5;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
        }
        else
        {
            g_render_pixel_shader_definition.PSCombinerCount = 1;
            g_render_pixel_shader_definition.PSRGBInputs[0] = 0x5080000;
            g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x15180000;
            g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
        }
        apply_pixel_shader_program(&g_render_pixel_shader_definition);
        break;
    }
}

byte g_sprite_render_state_dirty = true;


extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Sets the usual states for sprites if something else has changed them.
// @retail 0x4fe20
void sprite_set_default_states(void)
{
    if (g_sprite_render_state_dirty)
    {
        sprite_set_render_states(2, 0, 6);
        g_render_state_cache[_render_state_alpha_test_enabled] = 0;
        /* Turns the alpha test off and clears the color sign of stage 0. The barrier is there to match the
           original's code. */
        D3DDevice_SetRenderState_Simple(D3DSIMPLERENDERSTATEENCODE[D3DRS_ALPHATESTENABLE], 0);
        D3D__DirtyFlags |= D3DDIRTYFLAG_TEXTURE_STATE_0;
        _ReadWriteBarrier();
        D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
        D3D__TextureState[0][D3DTSS_COLORSIGN] = 0;
        D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
        g_render_state_cache[_render_state_alpha_blend_enabled] = 1;
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
        g_render_state_cache[_render_state_source_blend] = D3DBLEND_ONE;
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        g_render_state_cache[_render_state_destination_blend] = D3DBLEND_INVSRCALPHA;
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        g_render_state_cache[_render_state_blend_operation] = D3DBLENDOP_ADD;
        D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x4140000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x80c0000;
        D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
        g_sprite_render_state_dirty = false;
    }
}
#pragma function(_ReadWriteBarrier)

PRIVATE __forceinline void texture_surface_dimensions(long index, long *width, long *height)
{
    if (g_render_targets[index].data && !g_render_targets[index].is_pending_release)
    {
        *width = g_render_targets[index].width;
        *height = g_render_targets[index].height;
    }
    else
    {
        *width = 0;
        *height = 0;
    }
}

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

// Selects an engine texture and reports its size, defaulting to 1 by 1. Modes 10 and 12 use light data,
// 13 the shadow map, 16 the interface bitmap, 18 the unscaled screen copy and 24 and 25 the filter results.
// Mode 4 clears the binding. Mode 7 has no case here and shader_load_textures binds lightmaps for mode 11.
// @retail 0x19530
void texture_stage_set_engine_source(byte const *context, long stage, long mode, long *width, long *height)
{
    long surface;
again:
    *width = 1;
    *height = 1;
    switch (mode)
    {
    case 1: texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0xc), 0, stage, 0.0f); break;
    case 2: texture_stage_bind_render_target(stage, 1); break;
    case 3:
        texture_stage_bind_render_target(stage, 1);
        texture_surface_dimensions(1, width, height);
        break;
    case 4: g_texture_stage_storage.textures[1][stage] = NULL; break;
    case 5:
        texture_stage_bind_render_target(stage, g_render_main_target_index);
        render_target_get_size(g_render_main_target_index, width, height);
        break;
    case 6:
        texture_stage_bind_render_target(stage, 3);
        if (g_render_targets[3].data && !g_render_targets[3].is_pending_release)
        {
            *width = g_render_targets[3].width;
            *height = g_render_targets[3].height;
        }
        else { *width = 640; *height = 480; }
        break;
    case 9: texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 4), 0, stage, 0.0f); break;
    case 10:
        if (g_reset_storage.light_kind && g_reset_storage.shader)
        {
            if (*(dword *)g_reset_storage.shader & 0x80000) { mode = 18; goto again; }
            if (*(long *)(g_reset_storage.shader + 0xe0) != NONE && !g_light_shader_rendering)
                texture_stage_bind_render_target(stage, 13);
            else
                texture_stage_bind_typed_bitmap(stage, 0, *(long *)(g_reset_storage.shader + 0x7c), 1, 0, 0.0f);
        }
        else
        {
            if (!g_light_bitmap_missing_seen) g_light_bitmap_missing_seen = true;
            long tag = *(long *)(g_render_globals_definition + 0x64);
            if (tag != NONE)
            {
                s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, 1);
                if (bitmap) texture_stage_bind_bitmap(stage, bitmap, 0.0f);
            }
        }
        break;
    case 12:
        if (!g_reset_storage.light_kind) texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 4), 0, stage, 0.0f);
        else texture_stage_bind_typed_bitmap(stage, 0, *(long *)(g_reset_storage.shader + 0x7c), 1, 0, 0.0f);
        break;
    case 13:
        texture_stage_bind_render_target(stage, 9);
        texture_surface_dimensions(9, width, height);
        break;
    case 8:
        texture_stage_bind_render_target(stage, 10);
        texture_surface_dimensions(10, width, height);
        break;
    case 14: texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x14), 0, stage, 0.0f); break;
    case 15: texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x14), 1, stage, 0.0f); break;
    case 16:
        texture_stage_bind_tag_bitmap(g_interface_draw_inputs.bitmap_tag, g_interface_draw_inputs.bitmap_index, stage, 0.0f);
        if (g_interface_draw_inputs.bitmap_tag != NONE)
        {
            byte *definition = g_tag_instances[g_interface_draw_inputs.bitmap_tag & 0xffff].bytes;
            long clamped = PIN(g_interface_draw_inputs.bitmap_index, 0, *(long *)(definition + 0x44) - 1);
            if (clamped == g_interface_draw_inputs.bitmap_index)
            {
                byte *bitmap = *(byte **)(definition + 0x48) + g_interface_draw_inputs.bitmap_index * 0x74;
                *width = *(short *)(bitmap + 4);
                *height = *(short *)(bitmap + 6);
            }
        }
        break;
    case 17:
        texture_stage_bind_render_target(stage, 19);
        texture_surface_dimensions(19, width, height);
        break;
    case 18:
        if (!g_frame_storage.scaled)
        {
            surface = render_target_get_screen_copy();
            if (surface != NONE) goto set_surface;
        }
        texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x64), 0, stage, 0.0f);
        break;
    case 19: texture_stage_bind_render_target(stage, 21); texture_surface_dimensions(21, width, height); break;
    case 20: texture_stage_bind_render_target(stage, 22); texture_surface_dimensions(22, width, height); break;
    case 21: texture_stage_bind_render_target(stage, 13); texture_surface_dimensions(13, width, height); break;
    case 22: texture_stage_bind_render_target(stage, 17); texture_surface_dimensions(17, width, height); break;
    case 23: texture_stage_bind_render_target(stage, 23); texture_surface_dimensions(23, width, height); break;
    case 24:
    case 25:
        surface = g_screen_effect_filter_targets[mode - 24];
        if (surface != 25 && surface != 26 && surface != 27)
        {
            texture_stage_bind_render_target(stage, 1);
            break;
        }
    set_surface:
        texture_stage_bind_render_target(stage, surface);
        render_target_get_size(surface, width, height);
        break;
    case 26:
        {
            byte *definition = g_tag_instances[*(long *)(context + 8) & 0xffff].bytes;
            byte *parameters = *(byte **)(definition + 0x24);
            long index = *(short *)(*(byte **)(parameters + 0x60) + 0x10);
            if (index == -1)
            {
                definition = g_tag_instances[*(long *)(g_render_globals_definition + 0xd0) & 0xffff].bytes;
                parameters = *(byte **)(definition + 0x24);
                index = *(short *)(*(byte **)(parameters + 0x60) + 0x10);
            }
            byte *bitmap = *(byte **)(parameters + 8) + index * 12;
            texture_stage_bind_tag_bitmap(*(long *)bitmap, *(short *)(bitmap + 4), stage, 0.0f);
            break;
        }
    case 27:
        if (g_first_person_rendering)
        {
            texture_stage_bind_render_target(stage, 16);
            texture_surface_dimensions(16, width, height);
        }
        else
        {
            long tag = *(long *)(g_render_globals_definition + 0x64);
            if (tag != NONE)
            {
                s_bitmap_element *bitmap = bitmap_tag_get_bitmap(tag, 0);
                if (bitmap) texture_stage_bind_bitmap(stage, bitmap, 0.0f);
            }
            *width = 4;
            *height = 4;
        }
        break;
    default: __assume(0);
    }
}


// Fills the texture stages of the shader state from a pass's list of bindings. A binding names a texture of
// the shader, or else one of the engine's own textures, of which 11 is the lightmap of the current geometry.
// Every field is addressed from the state at each use to match the original's code.
// @retail 0x18a90
void shader_load_textures(byte *state, word const *descriptor)
{
    byte *binding = *(byte **)(*(byte **)(state + 0x20) + 0xc) + (*descriptor & 0x1ff) * 4;
    for (long i = 0; i < (*descriptor >> 9); i++)
    {
        if (binding[0] != 0xff)
        {
            memcpy(state + 0x1320 + binding[2] * 0x40, state + 0x320 + (signed char)binding[0] * 0x40, 0x40);
            if (binding[3] & 2)
            {
                if (*(long *)(state + 0x320 + (signed char)binding[0] * 0x40) != NONE)
                {
                    byte *definition = g_tag_instances[*(long *)(state + 0x320 + (signed char)binding[0] * 0x40) & 0xffff].bytes;
                    if ((real)*(long *)(definition + 0x44) > *(real *)(state + 0x338 + (signed char)binding[0] * 0x40))
                    {
                        byte *bitmap = *(byte **)(definition + 0x48) + floor_to_long_inline(*(real *)(state + 0x338 + (signed char)binding[0] * 0x40)) * 0x74;
                        if (bitmap[0xe] & 0x10)
                        {
                            *(long *)(state + 0x328 + (signed char)binding[0] * 0x40) = *(short *)(bitmap + 4);
                            *(long *)(state + 0x32c + (signed char)binding[0] * 0x40) = *(short *)(bitmap + 6);
                        }
                    }
                }
            }
            *(dword *)(state + 0x1420) |= 1 << binding[2];
        }
        else if (binding[1])
        {
            if (binding[1] != 11)
            {
                *(long *)(state + 0x1320 + binding[2] * 0x40) = NONE;
                texture_stage_set_engine_source(state, (short)binding[2], (signed char)binding[1],
                    (long *)(state + 0x1328 + binding[2] * 0x40), (long *)(state + 0x132c + binding[2] * 0x40));
            }
            else
            {
                bool available = false;
                if (g_level_baked_lighting && *(long *)((byte *)g_level_baked_lighting + 0x80) > 0 && g_loaded_level_section)
                {
                    byte *first = *(byte **)((byte *)g_level_baked_lighting + 0x84);
                    if (*(long *)(first + 0x1c) != NONE && *(long *)(first + 4) == *(long *)((byte *)g_loaded_level_section + 8))
                        available = true;
                }
                if (available && g_reset_storage.bitmap_index != NONE)
                {
                    byte *location = *(byte **)((byte *)g_level_baked_lighting + 0x84);
                    if (*(long *)(state + 0x1320 + binding[2] * 0x40) != *(long *)(location + 0x1c)
                        || *(real *)(state + 0x1338 + binding[2] * 0x40) != (real)g_reset_storage.bitmap_index)
                    {
                        byte *definition = g_tag_instances[*(long *)(location + 0x1c) & 0xffff].bytes;
                        byte *bitmap = *(byte **)(definition + 0x48) + g_reset_storage.bitmap_index * 0x74;
                        *(real *)(state + 0x1330 + binding[2] * 0x40) = 3.0f;
                        *(long *)(state + 0x1320 + binding[2] * 0x40) = *(long *)(location + 0x1c);
                        *(real *)(state + 0x1338 + binding[2] * 0x40) = (real)g_reset_storage.bitmap_index;
                        short width = *(short *)(bitmap + 4);
                        short height = *(short *)(bitmap + 6);
                        long maximum = width > height ? width : height;
                        *(real *)(state + 0x1334 + binding[2] * 0x40) = (real)log((double)maximum) * 0.6931471824645996f;
                    }
                    *(dword *)(state + 0x1420) |= 1 << binding[2];
                }
                else
                    *(long *)(state + 0x1320 + binding[2] * 0x40) = *(long *)(g_render_globals_definition + 0x64);
            }
        }
        else
            *(long *)(state + 0x1320 + binding[2] * 0x40) = NONE;
        binding += 4;
    }
}

void __stdcall shader_pass_apply(byte *state, long tag, long first, long second,
    long third, long fourth, real scale);

// Applies a pass of a shader through shader_pass_apply. If something else changed the shader state, it is
// reset first, and the light settings of the shader's tag are kept for the pass, or zeros when it has none.
// @retail 0x1bbf0
void shader_pass_set(long tag, long first, long second, long third, long fourth, real scale)
{
    if (g_render_shader_state_dirty)
    {
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        D3DDevice_SetRenderState(D3DRS_LOGICOP, 0);
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
        D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        D3DDevice_SetRenderState(D3DRS_SAMPLEALPHA, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
        D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x900);
        D3DDevice_SetRenderState(D3DRS_FRONTFACE, 0x900);
        D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
        D3DDevice_SetTextureStageState(1, D3DTSS_COLORSIGN, 0);
        D3DDevice_SetTextureStageState(2, D3DTSS_COLORSIGN, 0);
        D3DDevice_SetTextureStageState(3, D3DTSS_COLORSIGN, 0);
        g_texture_stage_storage.textures[1][0] = NULL;
        g_texture_stage_storage.textures[1][1] = NULL;
        g_texture_stage_storage.textures[1][2] = NULL;
        g_texture_stage_storage.textures[1][3] = NULL;
        g_render_shader_state_dirty = false;
    }
    if (tag != NONE && ((dword *)g_tag_instances)[(short)tag * 4] == 0x73686164)
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        g_reset_storage.secondary_color_mode = *(word *)(definition + 0x3e);
        g_reset_storage.material_switch = *(word *)(definition + 0x40);
        g_reset_storage.primary_light_scale = *(real *)(definition + 0x44);
        g_reset_storage.ambient_light_boost = *(real *)(definition + 0x48);
    }
    else
    {
        g_reset_storage.secondary_color_mode = 0;
        g_reset_storage.material_switch = 0;
        g_reset_storage.primary_light_scale = 0.0f;
        g_reset_storage.ambient_light_boost = 0.0f;
    }
    shader_pass_apply(g_reset_storage.data, tag, first, second, third, fourth, scale);
}

// What shader_draw_to_target looks up on its way to a pass. The values are fields of one struct to match the
// original's code.
struct s_shader_pass_lookup
{
    byte *definition;
    byte *shader;
    long pass;
    byte *pass_entry;
    byte *pass_definition;
    byte *records;
    byte *record;
    long program;
};

// Applies the requested pass or all passes of a shader stage, skipping variants without a vertex program.
// With copy set, each pass fills the target levels. Otherwise it only selects the target. Returns true if
// at least one pass was applied.
// @retail 0x16610
bool __stdcall shader_draw_to_target(long tag, long stage, long wanted_pass, long variant,
    long target, bool copy)
{
    bool result = false;
    if (tag != NONE)
    {
        s_shader_pass_lookup lookup;
        lookup.definition = g_tag_instances[tag & 0xffff].bytes;
        lookup.shader = g_tag_instances[*(long *)(lookup.definition + 4) & 0xffff].bytes;
        byte *tables = *(byte **)(lookup.shader + 0x5c);
        // Clamping index 0 to the last entry gives -1 for an empty table, so the lookup is skipped.
        long entry_index = 0;
        if (entry_index > *(long *)tables - 1)
            entry_index = *(long *)tables - 1;
        if (entry_index == 0)
        {
            byte *entry = *(byte **)(tables + 4);
            if (*(dword *)(entry + 2) & (1 << stage))
            {
                word *passes = (word *)*(byte **)(tables + 0xc) + (*(word *)entry & 0x1ff) + stage;
                for (lookup.pass = 0; lookup.pass < (*passes >> 9); ++lookup.pass)
                {
                    if (wanted_pass == NONE || wanted_pass == lookup.pass)
                    {
                        lookup.pass_entry = *(byte **)(tables + 0x14) + ((*passes & 0x1ff) + lookup.pass) * 10;
                        lookup.pass_definition = g_tag_instances[*(long *)(lookup.pass_entry + 4) & 0xffff].bytes;
                        lookup.records = *(byte **)(lookup.pass_definition + 0x20);
                        lookup.record = *(byte **)(lookup.records + 4) + variant * 0x132;
                        if (*(long *)(lookup.record + 0x100) != NONE)
                        {
                            g_render_shader_state_dirty = true;
                            shader_state_reset((s_render_reset_state *)g_reset_storage.data);
                            shader_pass_set(tag, 0, stage, lookup.pass, variant, 0.0f);
                            lookup.program = *(long *)(lookup.record + 0x100);
                            vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, lookup.program, 0);
                            vertex_shader_apply(g_shader_storage.binding_cache);
                            texture_stages_apply();
                            g_render_state_cache[_render_state_cull_mode] = 0;
                            D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
                            if (copy) render_target_fill_levels(target);
                            else surface_select_with_viewport((short)target, 0, false);
                            result = true;
                        }
                    }
                }
            }
        }
    }
    return result;
}

extern long g_render_mode_target;
void __stdcall render_target_copy_screen(long target, bool multiple);
long render_mode_from_shader_setting(long format);
void shader_inputs_set_context(void *state);

// Updates up to two rendered textures for the requested stage. Stage 15 can also request a screen copy.
// @retail 0x1c0d0
void shader_update_render_textures(long tag, long stage)
{
    if (tag != NONE)
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (*(long *)(definition + 4) != NONE)
        {
            byte *shader = g_tag_instances[*(long *)(definition + 4) & 0xffff].bytes;
            bool changed = false;
            if ((shader[0xe] & 1) && stage == 15)
            {
                render_target_copy_screen(NONE, true);
                changed = true;
            }
            long first = *(long *)(shader + 0x44);
            if (first != NONE && render_mode_from_shader_setting(*(short *)(shader + 0x48)) == stage)
            {
                shader_draw_to_target(first, stage, NONE, 0, 13, true);
                changed = true;
            }
            long second = *(long *)(shader + 0x50);
            if (second != NONE && render_mode_from_shader_setting(*(short *)(shader + 0x54)) == stage)
            {
                shader_draw_to_target(second, stage, NONE, 0, 17, true);
                changed = true;
            }
            if (changed)
            {
                if (g_render_mode_target != NONE)
                    surface_select_with_viewport((short)g_render_mode_target, 0, true);
                else
                    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
                g_render_shader_state_dirty = true;
                shader_state_reset((s_render_reset_state *)g_reset_storage.data);
            }
        }
    }
}

extern real g_render_detail_scale;



// Applies a shader pass for a part of a visible entry, scaled by its size on screen. The parameter tag is the
// stage of the pass and first the shader's tag. Stage 10 also adds an offset to the depth.
// @retail 0x4d9c0
void visible_part_apply_shader(byte const *source, long tag, byte value, short index,
    long first, long second, long third, long fourth)
{
    s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
    real scale = value * *(real const *)(source + 0x2c) * g_render_detail_scale * 4.0f;
    if (tag == 10)
    {
        g_render_state_cache[_render_state_solid_offset_enabled] = 1;
        D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
        real offset = 550.0f;
        g_render_state_cache[_render_state_polygon_offset] = *(dword *)&offset;
        D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, *(dword *)&offset);
        real slope = 2.0f;
        g_render_state_cache[_render_state_polygon_offset_slope] = *(dword *)&slope;
        D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, *(dword *)&slope);
    }
    shader_inputs_set_context(*(void **)entry->draw_context);
    shader_pass_set(first, second, tag, third, fourth, scale);
}

extern real g_screen_effect_primary_weight, g_screen_effect_secondary_weight;
real g_screen_effect_third_weight, g_screen_effect_fourth_weight;
byte g_screen_effect_blur_size_raised;
struct s_filter_vector { real x, y, z, w; };
s_filter_vector const *g_real_math_zero_vector4d = (s_filter_vector const *)g_real_math_zero_components;
void render_target_set_size(long index, dword width, dword height);
long render_filter_radial_blur(long count, long source, real radius, real low, real high, long target,
    long alternate, long output, bool configure, bool full_surface, real scale);
long render_filter_blur(long source, real passes, real distortion, real falloff,
    long target, long alternate, long unused, long configure, long full_surface,
    real scale, real offset);

struct s_filter_coordinates
{
    word flags[4];
    s_filter_vector offsets[4];
};

// Draws the grid in strips for each usable screen effect pass, then applies its blurs. The first two
// weights select the shader variant. The while loops match the original's code.
// @retail 0x2d140
void screen_effect_draw(long tag, real const *weights, long columns, long rows, s_filter_vector const *grid)
{
    memcpy(&g_screen_effect_primary_weight, &weights[0], sizeof(real));
    memcpy(&g_screen_effect_secondary_weight, &weights[1], sizeof(real));
    memcpy(&g_screen_effect_third_weight, &weights[2], sizeof(real));
    memcpy(&g_screen_effect_fourth_weight, &weights[3], sizeof(real));
    if (tag == NONE) return;
    bool visible = g_render_view_storage.camera.left < g_render_view_storage.camera.right && g_render_view_storage.camera.top < g_render_view_storage.camera.bottom;
    if (!visible || g_render_main_target_index) return;
    byte const *definition = g_tag_instances[tag & 0xffff].bytes;
    long width = g_render_view_storage.camera.right - g_render_view_storage.camera.left, height = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
    long material = *(long const *)(definition + 0x44);
    s_tag_instance const *instance = &g_tag_instances[(short)material];
    dword group = *(dword const *)instance->group_and_index;
    byte const *parameters;
    if (group == 0x5052544d || group == 0x70727433)
        parameters = (byte const *)particle_get_tag_interface(material)->particle_get_material_parameters();
    else
    {
        byte const *shader_definition = g_tag_instances[material & 0xffff].bytes;
        parameters = *(byte **)(shader_definition + 0x24);
    }
    byte const *shader = g_tag_instances[*(long const *)parameters & 0xffff].bytes;
    byte const *tables = *(byte **)(shader + 0x5c);
    byte const *shader_entry = *(byte **)(tables + 4);
    word range = *((word *)*(byte **)(tables + 0xc) + (*(word *)shader_entry & 0x1ff) + 15);
    long pass_count = range >> 9;
    long width0, height0, width1, height1, width2, height2, width3, height3;
    texture_surface_dimensions(1, &width0, &height0);
    texture_surface_dimensions(25, &width1, &height1);
    texture_surface_dimensions(26, &width2, &height2);
    texture_surface_dimensions(27, &width3, &height3);
    box2f viewport;
    viewport.x0 = (real)g_render_view_storage.camera.left;
    viewport.y0 = (real)g_render_view_storage.camera.top;
    viewport.x1 = (real)g_render_view_storage.camera.right;
    viewport.y1 = (real)g_render_view_storage.camera.bottom;
    for (long record_index = 0; record_index < *(long const *)(definition + 0x88); ++record_index)
    {
        byte const *record = *(byte **)(definition + 0x8c) + record_index * 0xac;
        short pass_word = *(short const *)(record + 8);
        long pass = record_index;
        if (pass_word != NONE) pass = pass_word;
        long variant;
        if (weights[0] == 0.0f)
        {
            if (weights[1] == 0.0f) variant = ((signed char const *)record)[0xc];
            else variant = ((signed char const *)record)[0xe];
        }
        else if (weights[1] == 0.0f) variant = ((signed char const *)record)[0xd];
        else variant = ((signed char const *)record)[0xf];
        bool valid = PIN(pass, 0, pass_count - 1) == pass && variant != NONE;
        if (!valid) continue;
        long target;
        word resolution = *(word const *)(record + 0x60);
        switch (resolution)
        {
        case 0: target = 0; break;
        case 1: target = 1; render_target_set_size(target, width, height); break;
        case 2: target = 1; render_target_set_size(target, width / 2, height / 2); break;
        case 3: target = 1; render_target_set_size(target, width / 4, height / 4); break;
        default: __assume(0);
        }
        if (!shader_draw_to_target(*(long const *)(definition + 0x44), 15, pass, variant, target, false)) continue;
        s_filter_coordinates const *coordinates = NULL;
        long coordinates_count = *(long const *)(record + 0x58);
        if (coordinates_count > 0)
            coordinates = *(s_filter_coordinates **)(record + 0x5c);
        long row = 0;
        while (row < rows - 1)
        {
            D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
            long column = 0;
            while (column < columns)
            {
                long side = 0;
                while (side <= 1)
                {
                    real const *vertex = (real const *)&grid[(row + side) * columns + column];
                    long attribute = 0;
                    while (attribute < 4)
                    {
                        real value[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                        switch (((word const *)(record + 0x50))[attribute])
                        {
                        case 0: value[0] = vertex[2]; value[1] = vertex[3]; break;
                        case 1: value[0] = (vertex[0] - viewport.x0) / (viewport.x1 - viewport.x0);
                            value[1] = (vertex[1] - viewport.y0) / (viewport.y1 - viewport.y0); break;
                        case 2: value[0] = vertex[0] - viewport.x0; value[1] = vertex[1] - viewport.y0; break;
                        case 3: value[0] = vertex[0]; value[1] = vertex[1]; break;
                        case 4: memcpy(value, g_real_math_zero_vector4d, sizeof(value)); break;
                        default: __assume(0);
                        }
                        if (coordinates)
                        {
                            real const *offset = (real const *)&coordinates->offsets[attribute];

                            value[0] += offset[0];
                            value[1] += offset[1];
                            value[2] += offset[2];
                            value[3] += offset[3];
                            if (coordinates->flags[attribute] & 1)
                            {
                                value[0] *= g_render_view_storage.camera.far_distance;
                                value[1] *= g_render_view_storage.camera.far_distance;
                            }
                        }
                        D3DDevice_SetVertexData4f(attribute + 1, value[0], value[1], value[2], value[3]);
                        ++attribute;
                    }
                    point2f point;
                    switch (*(word const *)(record + 0x60))
                    {
                    case 0: point = *(point2f const *)vertex; break;
                    case 1:
                        point.x = vertex[0] - viewport.x0;
                        point.y = vertex[1] - viewport.y0;
                        break;
                    case 2:
                        point.x = (vertex[0] - viewport.x0) * 0.5f;
                        point.y = (vertex[1] - viewport.y0) * 0.5f;
                        break;
                    case 3:
                        point.x = (vertex[0] - viewport.x0) * 0.25f;
                        point.y = (vertex[1] - viewport.y0) * 0.25f;
                        break;
                    default: __assume(0);
                    }
                    D3DDevice_SetVertexData4f(D3DVSDE_POSITION, point.x, point.y, 16777215.0f, 16777215.0f);
                    ++side;
                }
                ++column;
            }
            D3DDevice_End();
            ++row;
        }
        for (long filter = 0; filter < *(long const *)(record + 0xa4); ++filter)
        {
            byte const *entry = *(byte **)(record + 0xa8) + filter * 0x5c;
            long result = target;
            long output, alternate;
            if (filter == 0)
            {
                output = 25;
                alternate = 26;
            }
            else
            {
                output = 27;
                alternate = g_screen_effect_filter_targets[0] == 25 ? 26 : 25;
            }
            if (!(*(word const *)entry & 1) || weights[0] != 0.0f)
            {
                if (!(*(word const *)entry & 2) || weights[1] != 0.0f)
                {
                    long target_width = 0, target_height = 0;
                    render_target_get_size(target, &target_width, &target_height);
                    long scaled_width = (long)(*(real const *)(entry + 0x58) * (real)target_width > 64.0f ? *(real const *)(entry + 0x58) * (real)target_width : 64.0f);
                    long scaled_height = (long)(*(real const *)(entry + 0x58) * (real)target_height > 64.0f ? *(real const *)(entry + 0x58) * (real)target_height : 64.0f);
                    if (scaled_width * scaled_height > 76800)
                    {
                        real scale = sqrtf(76800.0f / (target_width * target_height));
                        scaled_width = (long)((real)target_width * scale);
                        scaled_height = (long)((real)target_height * scale);
                        if (scaled_width < 64 || scaled_height < 64)
                        {
                            if (!g_screen_effect_blur_size_raised) g_screen_effect_blur_size_raised = true;
                            scaled_width = 64;
                            scaled_height = 64;
                        }
                    }
                    render_target_set_size(output, scaled_width, scaled_height);
                    render_target_set_size(alternate, scaled_width, scaled_height);
                    if (*(word const *)entry & 4)
                        result = render_filter_radial_blur((long)*(real const *)(entry + 0x44), target,
                            *(real const *)(entry + 0x48), *(real const *)(entry + 0x50),
                            *(real const *)(entry + 0x54), output, alternate,
                            NONE, true, false, 0.0f);
                    else result = render_filter_blur(target, *(real const *)(entry + 0x44),
                        *(real const *)(entry + 0x48), *(real const *)(entry + 0x4c),
                        output, alternate, NONE, 1, 0, 0.0f, 0.0f);
                }
            }
            g_screen_effect_filter_targets[filter] = result;
        }
    }
    // The original writes target 26's saved size to target 25, overwriting the size just restored
    // there and leaving target 26 unchanged.
    render_target_set_size(1, width0, height0);
    render_target_set_size(25, width1, height1);
    render_target_set_size(25, width2, height2);
    render_target_set_size(27, width3, height3);
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    memset(g_screen_effect_filter_targets, NONE, sizeof(g_screen_effect_filter_targets));
}

// What material_pass_select looks up on its way to a pass. The values are fields of one struct to match the
// original's code.
struct s_shader_variant_lookup
{
    s_tag_instance const *instance;
    byte const *parameters;
    byte *definition;
    byte *tables;
    byte *entry;
    byte *pass;
    word *range;
    byte *pass_definition;
    byte *records;
    byte *record;
    long program;
};

// Applies one pass of a material and loads its vertex program. Without a tag the pass is that of the default
// material, but the program is still looked up with the missing tag.
// @retail 0x4b2d0
void material_pass_select(long tag, long first, long third, long second, long fourth)
{
    long selected = tag == NONE ? *(long *)(g_render_globals_definition + 0xd0) : tag;
    s_shader_variant_lookup lookup;
    lookup.instance = &g_tag_instances[(short)tag];
    dword group = *(dword const *)lookup.instance->group_and_index;
    if (group == 0x5052544d || group == 0x70727433)
        lookup.parameters = (byte const *)particle_get_tag_interface(tag)->particle_get_material_parameters();
    else lookup.parameters = *(byte **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
    lookup.definition = g_tag_instances[*(long const *)lookup.parameters & 0xffff].bytes;
    lookup.tables = *(byte **)(lookup.definition + 0x5c);
    lookup.entry = *(byte **)(lookup.tables + 4) + first * 10;
    lookup.range = (word *)*(byte **)(lookup.tables + 0xc) + ((*(word *)lookup.entry & 0x1ff) + second);
    lookup.pass = *(byte **)(lookup.tables + 0x14) + ((*lookup.range & 0x1ff) + fourth) * 10;
    lookup.pass_definition = g_tag_instances[*(long *)(lookup.pass + 4) & 0xffff].bytes;
    lookup.records = *(byte **)(lookup.pass_definition + 0x20);
    lookup.record = *(byte **)(lookup.records + 4) + third * 0x132;
    lookup.program = *(long *)(lookup.record + 0x100);
    shader_pass_set(selected, first, second, fourth, third, 640.0f);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, lookup.program, 0);
}

#include "geometry_cache.h"
dword g_placement_quads_sizes_initialized, g_placement_flat_shapes_sizes_initialized;
real g_placement_quad_small_minimum_size, g_placement_quad_small_middle_size, g_placement_quad_small_maximum_size, g_placement_quad_large_minimum_size, g_placement_quad_large_middle_size, g_placement_quad_large_maximum_size;
real g_placement_flat_small_minimum_size, g_placement_flat_small_middle_size, g_placement_flat_small_maximum_size, g_placement_flat_large_minimum_size, g_placement_flat_shape_middle_size, g_placement_flat_shape_largest_size;
real g_placement_fade_scale_table[3], g_placement_fade_bias_table[3];

struct s_octree_output { long node; point3f center; };
extern s_octree_output g_placement_visible_cells[256];
struct s_placement_tint_settings;
void placement_get_instance_colors(s_placement_tint_settings const *settings, byte const *data, color3f *light, color3f *color);
vector3f *placement_unpack_direction(vector3f *out, dword packed);
vector3f *placement_unpack_up_vector(vector3f *out, dword packed);
inline vector3f *vector3f_normalize_in_place(vector3f *vector);
point3f *placement_unpack_position(dword first, dword second, dword third, point3f *out);
vector3f *vector3f_get_any_perpendicular(vector3f const *vector, vector3f *perpendicular);
void matrix4x3_from_euler_angles(real first, real second, real third, transform4x3f *out);
extern real const g_real_math_two_pi;
real g_placement_full_turn_radians = g_real_math_two_pi;

struct s_placement_instance
{
    dword packed;
    dword coordinates;
    dword color;
    dword light;
    dword direction;
    real distance;
};

struct s_placement_block_contents
{
    long count;
    s_placement_instance const *vertices;
    byte unknown08[0x58 - 8];
    s_stream_description stream;
};

typedef char assert_4e260_stream[(offsetof(s_placement_block_contents, stream) == 0x58) ? 1 : -1];

struct s_placement_block
{
    s_geometry_block_info block;
    long count;
    s_placement_block_contents const *geometry;
};

struct s_placement_batch
{
    signed char model;
    byte unknown01[5];
    short page;
    short first;
    short count;
    byte unknown0c[12];
};

struct s_placement_table_view
{
    byte unknown00[0x10];
    long page_count;
    s_placement_block *pages;
    long placement_count;
    s_placement_batch const *placements;
};

typedef char assert_4e260_vertex[(sizeof(s_placement_instance) == 24) ? 1 : -1];
typedef char assert_4e260_page[(sizeof(s_placement_block) == 0x2c) ? 1 : -1];
typedef char assert_4e260_placement[(sizeof(s_placement_batch) == 24) ? 1 : -1];

struct s_placement_index_range
{
    dword unknown00;
    word first;
    word count;
};

struct s_placement_variant
{
    byte unknown00[8];
    byte flags;
    byte unknown09;
    byte variant;
    byte unknown0b;
    real_bounds size;
    byte unknown14[0x14];
};

struct s_placement_kind
{
    byte unknown00[0xc];
    long count;
    s_placement_variant const *settings;
};

struct s_placement_definition
{
    byte unknown00[8];
    real fade_start;
    real fade_scale;
    long group_count;
    s_placement_kind const *groups;
    long draw_count;
    s_placement_index_range const *draws;
    byte unknown20[8];
    long index_count;
    word const *indices;
    long stream_count;
    s_stream_description const *streams;
    s_geometry_block_info block;
};

typedef char assert_4e260_draw[(sizeof(s_placement_index_range) == 8) ? 1 : -1];
typedef char assert_4e260_setting[(sizeof(s_placement_variant) == 40) ? 1 : -1];
typedef char assert_4e260_group[(sizeof(s_placement_kind) == 20) ? 1 : -1];
typedef char assert_4e260_mesh[(sizeof(s_placement_definition) == 0x5c) ? 1 : -1];

struct s_placement_definition_lookup
{
    s_tag_reference const *entry;
    s_placement_definition *definition;
};

struct s_structure_placements_view
{
    s_match_globals base;
    long table_count;
    s_placement_table_view const *tables;
};

struct s_scenario_placement_palette
{
    s_palette_source_globals base;
    byte unknown218[0x378 - 0x218];
    long reference_count;
    s_tag_reference const *references;
};

typedef char assert_4e260_tables[(offsetof(s_structure_placements_view, tables) == 0x238) ? 1 : -1];
typedef char assert_4e260_references[(offsetof(s_scenario_placement_palette, references) == 0x37c) ? 1 : -1];

struct s_shader_pass_program_view
{
    byte unknown00[0x100];
    long program;
};

struct s_sorted_draw_record_view
{
    byte unknown00[4];
    byte variant;
    byte unknown05[3];
    word format;
    byte unknown0a[6];
    s_shader_pass_program_view const *pass;
};

typedef char assert_4e260_pass[(offsetof(s_sorted_draw_record_view, pass) == 0x10) ? 1 : -1];

// Draws placed models one by one. Each placement gives the position, rotation, size and color. Distance
// determines the fade. The handle holds the visible cell in the low 8 bits, the batch in the next 22 and the
// fade step in the top 2. The repeated lookups are there to match the original's code.
// @retail 0x4e260
void __stdcall placement_draw_models(long tag, long context, long first, long second,
    long third, dword handle, byte *material)
{
    shader_inputs_set_context(0);
    g_reset_storage.bitmap_index = NONE;
    if ((second == 1 || second == 2 || second == 15) && !(fabs(g_stipple_opacity - 1.0f) < 0.0001f))
    {
        D3DDevice_SetStipple(opacity_mask_for_value(1.0f));
        g_stipple_opacity = 1.0f;
    }
    device_state_write_cached(D3DRS_TWOSIDEDLIGHTING, 1);
    shader_inputs_set_context(0);
    s_octree_output *node = &g_placement_visible_cells[handle & 0xff];
    s_placement_table_view const *table = ((s_structure_placements_view const *)g_loaded_level_section)->tables;
    s_tag_reference const *references = ((s_scenario_placement_palette const *)g_scenario)->references;
    s_placement_batch const *record = table->placements + ((handle >> 8) & 0x3fffff);
    s_placement_definition_lookup model;
    model.entry = references + record->model;
    model.definition = TAG_GET(s_placement_definition, model.entry->tag_index);
    s_placement_block *page = table->pages + record->page;
    word const *indices = model.definition->indices;
    if (geometry_cache_block_acquire(&page->block, 3)
        && geometry_cache_block_acquire(&model.definition->block, 3))
    {
        real fade_start = model.definition->fade_start;
        real fade_scale = model.definition->fade_scale;
        real constants[4] = {g_placement_fade_scale_table[handle >> 30], g_placement_fade_bias_table[handle >> 30], 0.0f, 1.0f};
        D3DDevice_SetVertexShaderConstantFast(-43, constants, 1);
        point3f center;
        center.x = node->center.x - 4.0f;
        center.y = node->center.y - 4.0f;
        center.z = node->center.z - 4.0f;
        s_sorted_draw_record_view const *binding = (s_sorted_draw_record_view const *)material;
        vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, binding->pass->program, 1);
        s_stream_description const *stream = model.definition->streams;
        vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, stream->buffer,
            stream->stride, stream->offset, g_vertex_stream_descriptor_table[stream->format]);
        vertex_shader_apply(g_shader_storage.binding_cache);
        vertex_compression_set_constants(0, 0);
        shader_pass_set(tag, first, second, third, binding->variant, 10000.0f);
        for (long part = 0; part < record->count; ++part)
        {
            if (record->first + part < 0) continue;
            s_placement_block_contents const *geometry = page->geometry;
            if (record->first + part >= geometry->count) continue;
            s_placement_instance const *vertex = geometry->vertices + (record->first + part);
            dword packed = vertex->packed;
            s_placement_kind const *group = model.definition->groups + (packed & 7);
            s_placement_variant const *settings = group->settings + ((packed >> 3) & 0x3f);
            byte variant = settings->variant;
            if (variant >= model.definition->draw_count) continue;
            s_placement_index_range const *draw = model.definition->draws + variant;
            if (model.definition->draws[variant].count <= 0) continue;
            vector3f decoded_vector;
            vector3f packed_vector = *placement_unpack_direction(&decoded_vector, vertex->direction);
            point3f decoded_position;
            point3f position = *placement_unpack_position(vertex->coordinates & 0x3ff, (vertex->coordinates >> 10) & 0x3ff, vertex->coordinates >> 20, &decoded_position);
            real fraction = ((packed >> 16) & 0xf) * (1.0f / 15.0f);
            real alpha = (vertex->distance - fade_start) * fade_scale;
            color3f light, color;
            placement_get_instance_colors((s_placement_tint_settings const *)settings, (byte const *)vertex, &light, &color);
            light.red *= color.red; light.green *= color.green; light.blue *= color.blue;
            position.x += center.x; position.y += center.y; position.z += center.z;
            real size = (1.0f - fraction) * settings->size.lo + fraction * settings->size.hi;
            transform4x3f basis;
            if (settings->flags & 1)
            {
                real sine = (real)sin(((packed >> 9) & 0xf) * g_placement_full_turn_radians * (1.0f / 15.0f));
                real cosine = (real)cos(((packed >> 9) & 0xf) * g_placement_full_turn_radians * (1.0f / 15.0f));
                vector3f decoded_direction;
                basis.up = *placement_unpack_up_vector(&decoded_direction, packed >> 20);
                vector3f perpendicular, cross;
                vector3f_get_any_perpendicular(&basis.up, &perpendicular);
                cross3f(&basis.up, &perpendicular, &cross);
                vector3f_normalize_in_place(&basis.up);
                basis.forward.i = perpendicular.i * cosine + cross.i * sine;
                basis.forward.j = perpendicular.j * cosine + cross.j * sine;
                basis.forward.k = perpendicular.k * cosine + cross.k * sine;
                basis.left.i = cross.i * cosine - perpendicular.i * sine;
                basis.left.j = cross.j * cosine - perpendicular.j * sine;
                basis.left.k = cross.k * cosine - perpendicular.k * sine;
            }
            else
            {
                matrix4x3_from_euler_angles(((packed >> 9) & 0xf) * g_placement_full_turn_radians * (1.0f / 15.0f), 0.0f, 0.0f, &basis);
            }
            basis.position = position;
            real clamped_alpha = PIN(alpha, 0.0f, 1.0f);
            D3DDevice::SetVertexData4f(11, packed_vector.i, packed_vector.j, packed_vector.k, clamped_alpha);
            D3DDevice::SetVertexData4f(12, basis.forward.i * size, basis.left.i * size, basis.up.i * size, basis.position.x);
            D3DDevice::SetVertexData4f(13, basis.forward.j * size, basis.left.j * size, basis.up.j * size, basis.position.y);
            D3DDevice::SetVertexData4f(14, basis.forward.k * size, basis.left.k * size, basis.up.k * size, basis.position.z);
            D3DDevice::SetVertexData4f(15, light.red, light.green, light.blue, 1.0f);
            word count = draw->count;
            word first_index = draw->first;
            texture_stages_apply();
            D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, count, indices + first_index);
        }
    }
    device_state_write_cached(D3DRS_TWOSIDEDLIGHTING, 0);
}

// Draws a batch of placed quads with the vertex program of their type.
// @retail 0x4ede0
void __stdcall placement_draw_quads(long tag, long context, long first, long second,
    long third, dword handle, byte *material)
{
    if (!(g_placement_quads_sizes_initialized & 1))
    {
        g_placement_quads_sizes_initialized |= 1;
        g_placement_quad_large_middle_size = 128.0f;
        g_placement_quad_large_minimum_size = 64.0f;
        g_placement_quad_large_maximum_size = 512.0f;
    }
    if (!(g_placement_quads_sizes_initialized & 2))
    {
        g_placement_quads_sizes_initialized |= 2;
        g_placement_quad_small_minimum_size = 16.0f;
        g_placement_quad_small_middle_size = 32.0f;
        g_placement_quad_small_maximum_size = 64.0f;
    }
    byte *table = *(byte **)((byte *)g_loaded_level_section + 0x238);
    byte *record = *(byte **)(table + 0x1c) + ((handle >> 8) & 0x3fffff) * 24;
    byte *block = *(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c;
    if (geometry_cache_block_acquire((s_geometry_block_info *)block, 3))
    {
        byte *geometry = *(byte **)(block + 0x28) + 0x58;
        if (*(long *)(geometry + 0x10))
        {
            shader_inputs_set_context(0);
            vertex_compression_set_constants(0, 0);
            real constants[4];
            constants[0] = g_placement_fade_scale_table[handle >> 30];
            constants[1] = g_placement_fade_bias_table[handle >> 30];
            constants[2] = 0.0f;
            constants[3] = 1.0f;
            D3DDevice_SetVertexShaderConstantFast(-43, constants, 1);
            vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
                *(long *)(*(byte **)(material + 0x10) + 0x100), *(word *)(material + 8));
            vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(geometry + 0x10),
                geometry[1], *(long *)(geometry + 8), g_vertex_stream_descriptor_table[geometry[0]]);
            vertex_shader_apply(g_shader_storage.binding_cache);
            shader_pass_set(tag, first, second, third, material[4], 10000.0f);
            texture_stages_apply();
            D3DDevice_SetRenderState(D3DRS_ZBIAS, 1);
            D3DDevice_DrawVertices(D3DPT_QUADLIST, *(word *)(record + 0xc), *(word *)(record + 0xe));
            D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
        }
    }
}

// Draws a batch of placed quads of type 4 like those of type 3.
// @retail 0x4efa0
void __stdcall draw_placement_type_4(long tag, long context, long first, long second,
    long third, dword handle, byte *material)
{
    placement_draw_quads(tag, context, first, second, third, handle, material);
}

// Draws a batch of placed quads of type 5. The body is the same as that of draw_placement_type_4, and in the
// original the two functions share one address.
void __stdcall draw_placement_type_5(long tag, long context, long first, long second,
    long third, dword handle, byte *material)
{
    placement_draw_quads(tag, context, first, second, third, handle, material);
}

// Draws a batch of placed quads or triangles just above the surface they lie on.
// @retail 0x4ebd0
void __stdcall placement_draw_flat_shapes(long tag, long context, long first, long second,
    long third, dword handle, byte *material)
{
    if (!(g_placement_flat_shapes_sizes_initialized & 1))
    {
        g_placement_flat_shapes_sizes_initialized |= 1;
        g_placement_flat_shape_middle_size = 128.0f;
        g_placement_flat_large_minimum_size = 64.0f;
        g_placement_flat_shape_largest_size = 512.0f;
    }
    if (!(g_placement_flat_shapes_sizes_initialized & 2))
    {
        g_placement_flat_shapes_sizes_initialized |= 2;
        g_placement_flat_small_minimum_size = 16.0f;
        g_placement_flat_small_middle_size = 32.0f;
        g_placement_flat_small_maximum_size = 64.0f;
    }
    byte *table = placement_table_get();
    byte *record = *(byte **)(table + 0x1c) + ((handle >> 8) & 0x3fffff) * 24;
    byte *block = *(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c;
    s_tag_reference const *entry = *(s_tag_reference const **)((byte *)g_scenario + 0x37c) + (signed char)record[0];
    s_tag_reference const *const &reference = entry;
    byte *definition = g_tag_instances[reference->tag_index & 0xffff].bytes;
    byte *const &definition_ref = definition;
    byte *part = *(byte **)(definition_ref + 0x14) + record[1] * 20;
    if (geometry_cache_block_acquire((s_geometry_block_info *)block, 3))
    {
        byte *geometry = *(byte **)(block + 0x28);
        if (*(long *)(geometry + 0x28))
        {
            real constants[4];
            constants[0] = g_placement_fade_scale_table[handle >> 30];
            constants[1] = g_placement_fade_bias_table[handle >> 30];
            constants[2] = 0.0f;
            constants[3] = 1.0f;
            shader_inputs_set_context(0);
            D3DDevice_SetVertexShaderConstantFast(-43, constants, 1);
            vertex_compression_set_constants(0, 0);
            vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
                *(long *)(*(byte **)(material + 0x10) + 0x100), 0);
            vertex_stream_add((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(geometry + 0x28),
                geometry[0x19], *(long *)(geometry + 0x20), g_vertex_stream_descriptor_table[geometry[0x18]]);
            vertex_shader_apply(g_shader_storage.binding_cache);
            shader_pass_set(tag, first, second, third, material[4], 10000.0f);
            texture_stages_apply();
            D3DDevice_SetRenderState(D3DRS_ZBIAS, 1);
            if (part[4] == 1)
                D3DDevice_DrawVertices(D3DPT_QUADLIST, *(word *)(record + 0xc), *(word *)(record + 0xe));
            else if (part[4] == 2)
                D3DDevice_DrawVertices(D3DPT_TRIANGLELIST, *(word *)(record + 0xc), *(word *)(record + 0xe));
            D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
        }
    }
}

byte g_4c1a19;
__declspec(noinline) void immediate_primitive_end(void);
void render_state_set_blend_mode(short mode);
dword __cdecl pack_color4f(color4f const *color);

// Sets constants and up to three bitmaps for screen quads. A nonzero byte at offset 0x97 skips the usual
// render state and pixel shader setup.
// @retail 0x35b90
void __stdcall interface_quad_set_material(void *material)
{
    byte *source = (byte *)material;
    if (g_immediate_draw_active)
    {
        D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
        immediate_primitive_end();
        g_immediate_draw_active = false;
        g_immediate_draw_interrupted = true;
    }
    else g_immediate_draw_interrupted = false;
    if (!source[0x97])
    {
        g_render_shader_state_dirty = true;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    }
    g_4c1a19 = false;
    if (g_frame_storage.mode != 0) return;
    if (!source[0x97])
    {
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_ZENABLE, 0);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        device_state_write_cached(D3DRS_CULLMODE, 0x901);
        render_state_set_blend_mode(*(short *)(source + 0x94));
    }
    short width = (short)(g_frame_storage.right - g_frame_storage.left);
    short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
    real *offset = *(real **)(source + 4);
    real x = offset ? offset[0] * 2.0f / width : 0.0f;
    real y = offset ? offset[1] * -2.0f / height : 0.0f;
    real inverse_x = 1.0f / width;
    real transform[20];
    transform[0] = inverse_x * 2.0f;
    transform[1] = 0.0f;
    transform[2] = 0.0f;
    transform[3] = x - (inverse_x + 1.0f);
    transform[4] = 0.0f;
    real inverse_y = 1.0f / height;
    transform[5] = inverse_y * -2.0f;
    transform[6] = 0.0f;
    transform[7] = inverse_y + y + 1.0f;
    transform[8] = 0.0f;
    transform[9] = 0.0f;
    transform[10] = 0.0f;
    transform[11] = 0.5f;
    transform[12] = 0.0f;
    transform[13] = 0.0f;
    transform[14] = 0.0f;
    transform[15] = 1.0f;
    transform[16] = *(real *)(source + 0x40);
    transform[17] = *(real *)(source + 0x44);
    transform[18] = 0.0f;
    transform[19] = 1.0f;
    real constants[24];
    constants[0] = *(real *)(source + 0x48);
    constants[1] = *(real *)(source + 0x4c);
    constants[2] = *(real *)(source + 0x50);
    constants[3] = *(real *)(source + 0x54);
    constants[4] = source[8] ? 1.0f : 0.0f;
    constants[5] = source[8] ? 0.0f : 1.0f;
    constants[6] = source[9] ? 1.0f : 0.0f;
    constants[7] = source[9] ? 0.0f : 1.0f;
    constants[8] = source[0xa] ? 1.0f : 0.0f;
    constants[9] = source[0xa] ? 0.0f : 1.0f;
    {
        real *coordinates = *(real **)(source + 0x1c);
        constants[10] = coordinates ? coordinates[0] : 0.0f;
        constants[11] = coordinates ? coordinates[1] : 0.0f;
    }
    {
        real *coordinates = *(real **)(source + 0x20);
        constants[12] = coordinates ? coordinates[0] : 0.0f;
        constants[13] = coordinates ? coordinates[1] : 0.0f;
    }
    {
        real *coordinates = *(real **)(source + 0x24);
        constants[14] = coordinates ? coordinates[0] : 0.0f;
        constants[15] = coordinates ? coordinates[1] : 0.0f;
    }
    constants[16] = *(real *)(source + 0x28);
    constants[17] = *(real *)(source + 0x2c);
    constants[18] = *(real *)(source + 0x30);
    constants[19] = *(real *)(source + 0x34);
    constants[20] = *(real *)(source + 0x38);
    constants[21] = *(real *)(source + 0x3c);
    constants[22] = 0.0f;
    constants[23] = 0.0f;
    D3DDevice_SetVertexShaderConstant(81, transform, 5);
    D3DDevice_SetVertexShaderConstant(86, constants, 6);
    short stage = 0;
    do
    {
        byte *bitmap = *(byte **)(source + 0xc + stage * 4);
        if (!bitmap) break;
        g_texture_stage_storage.textures[1][stage] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
        int texture_width = *(short *)(bitmap + 4);
        int texture_height = *(short *)(bitmap + 6);
        g_texture_stage_dimensions.width[stage] = texture_width;
        g_texture_stage_dimensions.height[stage] = texture_height;
        sampler_state_write(stage, D3DTSS_ADDRESSU, source[0x18 + stage] ? 1 : 3);
        sampler_state_write(stage, D3DTSS_ADDRESSV, source[0x18 + stage] ? 1 : 3);
        sampler_state_write(stage, D3DTSS_MAGFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
        ++stage;
    } while (stage < 3);
    if (*(void **)(source + 0xc) && !source[0x97])
    {
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = (((*(void **)(source + 0x14) != 0) << 5) |
            (*(void **)(source + 0x10) != 0)) << 5 | (*(void **)(source + 0xc) != 0);
        color4f colors[3];
        for (long i = 0; i < 3; ++i)
        {
            color3f const *color = *(color3f **)(source + 0x58 + i * 8);
            *(color3f *)&colors[i].red = color ? *color : *(color3f *)g_color_rgb_white;
        }
        real *alpha = *(real **)(source + 0x84);
        colors[0].alpha = alpha ? *alpha : 1.0f;
        alpha = *(real **)(source + 0x88);
        colors[1].alpha = alpha ? *alpha : 1.0f;
        alpha = *(real **)(source + 0x8c);
        colors[2].alpha = alpha ? *alpha : 1.0f;
        g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&colors[0]);
        g_render_pixel_shader_definition.PSConstant1[0] = pack_color4f(&colors[1]);
        g_render_pixel_shader_definition.PSConstant0[1] = pack_color4f(&colors[2]);
        g_render_pixel_shader_definition.PSConstant0[4] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[5] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x89;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x89;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8010902;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18111912;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa010804;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xac;
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1a111814;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xac;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11102;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
        combiner_program_set(&g_render_pixel_shader_definition);
    }
    vertex_shader_select_built_in(0);
}

byte g_text_drawing_disabled;
short g_text_draw_call_count = 12;
typedef void (__stdcall *t_1f070_glyph)(long, long, long, long, long,
    real, real, real, real, real, real, real, long, long);
void __stdcall text_draw_with_shadow(long, long, long, long, long,
    real, real, real, real, real, real, real, long, long);
void __stdcall text_layout_lines(t_1f070_glyph callback, short_rectangle2d const *bounds,
    short *position, short_rectangle2d const *clip, short line_gap, real scale, dword const *text);
void immediate_draw_resume(void);

static __forceinline void text_rectangle_translate(short_rectangle2d *rectangle, short dx, short dy)
{
    rectangle->left += dx;
    rectangle->right += dx;
    rectangle->top += dy;
    rectangle->bottom += dy;
}

// Draws converted text in its bounds and clip rectangle with the font bitmap.
// @retail 0x1f070
void text_draw_characters(short_rectangle2d const *bounds, short_rectangle2d const *clip,
    short *position, long line_gap, dword const *text, real scale,
    void const *color, void const *shadow, bool preserve)
{
    short_rectangle2d wanted_clip;
    short_rectangle2d wanted_bounds;
    s_bitmap_view *bitmap;
    if (g_text_drawing_disabled || g_frame_storage.mode != 0) return;
    ++g_text_draw_call_count;
    bitmap = g_glyphs_storage.active ? g_glyphs_storage.bitmap : 0;
    if (!bitmap || !*text) return;
    /* Without bounds the text gets the whole window. The four fields from camera.top on are one rectangle. */
    if (!bounds)
    {
        wanted_bounds = g_render_view_storage.camera.outer;
        text_rectangle_translate(&wanted_bounds, -g_render_view_storage.camera.left, -g_render_view_storage.camera.top);
    }
    else
    {
        wanted_bounds = *bounds;
    }
    if (!clip)
    {
        wanted_clip = *(short_rectangle2d const *)&g_render_view_storage.camera.top;
        text_rectangle_translate(&wanted_clip, -g_render_view_storage.camera.left, -g_render_view_storage.camera.top);
    }
    else
    {
        long bottom = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top > clip->bottom ? clip->bottom : g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
        long right = g_render_view_storage.camera.right - g_render_view_storage.camera.left > clip->right ? clip->right : g_render_view_storage.camera.right - g_render_view_storage.camera.left;
        long top = clip->top < 0 ? 0 : clip->top;
        long left = clip->left < 0 ? 0 : clip->left;
        wanted_clip.left = (short)left;
        wanted_clip.top = (short)top;
        wanted_clip.right = (short)right;
        wanted_clip.bottom = (short)bottom;
    }
    byte material[0x98];
    memset(material, 0, sizeof(material));
    if (*((byte *)bitmap + 0xe) & 0x10)
    {
        *(real *)(material + 0x40) = 1.0f;
        *(real *)(material + 0x44) = 1.0f;
    }
    else
    {
        *(real *)(material + 0x40) = 1.0f / *(short *)((byte *)bitmap + 4);
        *(real *)(material + 0x44) = 1.0f / *(short *)((byte *)bitmap + 6);
    }
    *(s_bitmap_view **)(material + 0xc) = bitmap;
    *(real *)(material + 0x2c) = 1.0f;
    *(real *)(material + 0x28) = 1.0f;
    *(long *)(material + 0) = 0;
    material[0x96] = 0;
    *(word *)(material + 0x94) = 0;
    material[0x97] = preserve;
    if (color) *(void const **)(material + 0x58) = color;
    if (shadow) *(void const **)(material + 0x5c) = shadow;
    interface_quad_set_material(material);
    text_layout_lines(text_draw_with_shadow, &wanted_bounds, position, &wanted_clip,
        (short)line_gap, scale, text);
    immediate_draw_resume();
}

long unicode_escape_character_lookup(word character, bool *found);

struct s_interface_function_context;
void render_context_initialize(s_interface_function_context *context);
void render_model_get_shown_sections(long object_index, long tag, signed char *output, byte level);
bool render_model_sections_are_loaded(long tag, byte const *indices);
/* The array holds the section index chosen by render_model_get_shown_sections for each model region. */
struct s_model_permutations
{
    signed char indices[16];

    long build_node_matrices(long model_index, byte lod, transform4x3f const *nodes, long *node_count, long extra_bytes);
};
#include "render_memory.h"
void vertex_constants_set_current_nodes(long index);
bool geometry_part_skips_lightmap(long type);
extern dword g_geometry_cache_memory;

// Draws a whole model without an object from given node transforms, if its sections are loaded. Uses the
// passes of stage 15 and skips the parts of types 0, 1 and 5.
// @retail 0x4c690
void render_model_draw_with_nodes(long tag, transform4x3f const *nodes)
{
    byte context[0x78];
    s_model_permutations permutations;
    long node_count;
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 16);
    render_context_initialize((s_interface_function_context *)context);
    render_model_get_shown_sections(NONE, tag, permutations.indices, 4);
    if (render_model_sections_are_loaded(tag, (byte const *)permutations.indices))
    {
        long handle = permutations.build_node_matrices(tag, 4, nodes, &node_count, 0);
        *(long *)(context + 8) = handle;
        bool available = handle != NONE;
        if (available)
        {
            s_shader_transform_table *table = 0;
            if (available && render_memory_handle_valid(handle))
                table = (s_shader_transform_table *)(g_render_memory_arena.workspace.data + (handle & 0x0fffffff));
            g_render_model_transform_table = table;
            shader_inputs_set_context(context);
            for (long index = 0; index < *(long *)(definition + 0x1c); ++index)
            {
                long section_index = (byte)permutations.indices[index];
                if (section_index == 255) continue;
                byte *section = *(byte **)(definition + 0x28) + section_index * 0x5c;
                if (*(word *)(section + 4) <= 0 || *(word *)(section + 6) <= 0 || *(word *)(section + 8) <= 0) continue;
                byte *geometry = 0;
                if (!g_geometry_cache_memory || geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), 0))
                    geometry = *(byte **)(section + 0x34);
                short transform = *(short *)(section + 0x2c);
                if (transform != NONE)
                {
                    D3DDevice_SetVertexShaderConstantFast(-46, g_render_model_transform_table->transforms[transform], 3);
                    g_5093d8 = 0;
                }
                else vertex_constants_set_current_nodes(index);
                for (long part_index = 0; part_index < *(long *)geometry; ++part_index)
                {
                    byte *part = *(byte **)(geometry + 4) + part_index * 0x48;
                    short material_index = *(short *)(part + 4);
                    if (material_index == NONE) continue;
                    byte *material = *(byte **)(definition + 0x64) + material_index * 0x20;
                    long part_type = *(word *)part;
                    if (part_type == 0 || part_type == 5 || part_type == 1) continue;
                    if (*(long *)(material + 0xc) == NONE) continue;
                    byte *shader = g_tag_instances[*(long *)(material + 0xc) & 0xffff].bytes;
                    byte *shader_definition = g_tag_instances[*(long *)(shader + 4) & 0xffff].bytes;
                    byte *tables = *(byte **)(shader_definition + 0x5c);
                    byte *stage = *(byte **)(tables + 4);
                    if (!(*(dword *)(stage + 2) & 0x8000)) continue;
                    word *passes = (word *)(*(byte **)(tables + 0xc) + (*(word *)stage & 0x1ff) * 2 + 0x1e);
                    for (long pass = 0; pass < (*passes >> 9); ++pass)
                    {
                        bool prepared = false;
                        if (geometry_part_skips_lightmap(*(word *)part))
                        {
                            byte *entry = *(byte **)(tables + 0x14) + ((*passes & 0x1ff) + pass) * 10;
                            byte *pass_definition = g_tag_instances[*(long *)(entry + 4) & 0xffff].bytes;
                            byte *program = *(byte **)(*(byte **)(pass_definition + 0x20) + 4);
                            prepared = geometry_part_set_vertex_shader(*(long *)(program + 0x100), section + 4, (word const *)part,
                                geometry, 0, 0, 0);
                        }
                        if (prepared)
                        {
                            if (*(long *)(definition + 0x14) > 0)
                                vertex_compression_set_constants(*(real **)(definition + 0x18), *(word *)(section + 0x1a));
                            else vertex_compression_set_constants(0, 0);
                            shader_pass_set(*(long *)(material + 0xc), 0, 15, pass, 0, 1024.0f);
                            D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
                            long count = *(word *)(part + 8);
                            word const *vertices = *(word **)(geometry + 0x24) + *(word *)(part + 6);
                            texture_stages_apply();
                            D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, count, vertices);
                        }
                    }
                }
            }
            g_render_model_transform_table = 0;
        }
    }
    D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
}

class c_text_string
{
public:
    void text_draw_string_keep_states(short_rectangle2d const *bounds, real scale) const;
};

// Writes up to 2047 characters as 32-bit values followed by a zero. A recognized | escape becomes one
// character. An unknown escape keeps the | and leaves the next character for the next iteration.
PRIVATE __forceinline void convert_1fa50_text(word const *text, dword *out)
{
    long remaining = 2048;
    do
    {
        if (remaining == 1) { *out = 0; break; }
        word const *next = text + 1;
        word first = *text;
        long value;
        if (first == 0x7c)
        {
            bool recognized = false;
            word escape_character = *next;
            value = unicode_escape_character_lookup(escape_character, &recognized);
            if (recognized) ++next;
        }
        else value = first;
        text = next;
        *out = value;
        if (!value) break;
        ++out;
        --remaining;
    } while (remaining > 0);
}

// Replaces a string's escape characters and draws it with the given clip, scale, color and shadow.
// @retail 0x1fa50
void text_draw_string(short_rectangle2d const *bounds, word const *string, void const *clip,
    void const *position, long line_gap, real scale, long color, void const *shadow)
{
    dword text[2048];
    convert_1fa50_text(string, text);
    text_draw_characters(bounds, (short_rectangle2d const *)clip, (short *)position,
        line_gap, text, scale, (void const *)color, shadow, false);
}

// Draws a string in its bounds with the default color and scale.
// @retail 0x1fa30
void text_draw_string_in_bounds(short_rectangle2d *bounds, word const *text)
{
    text_draw_string(bounds, text, 0, 0, 0, 1.0f, 0, 0);
}

// Draws scaled text while skipping the usual render state and pixel shader setup for the font bitmap.
// @retail 0x1fb10
void c_text_string::text_draw_string_keep_states(short_rectangle2d const *bounds, real scale) const
{
    dword text[2048];
    convert_1fa50_text((word const *)this, text);
    text_draw_characters(bounds, 0, 0, 0, text, scale, 0, 0, true);
}

s_render_frame_parameters g_frame_parameters;
extern dword g_render_default_near_clip, g_render_default_far_clip;

real g_fog_gamma_weight, g_fog_gamma;
real g_render_current_gamma = 1.0f;
byte g_485a45, g_object_shadows_rendering;
void visibility_slots_begin_frame(void);
void geometry_cache_update(void);
void texture_cache_update_frame(void);
void render_targets_update(void);
void light_samples_update(void);

// Starts the frame and updates the caches and gamma ramp. The depth range uses the clip distances in
// effect before this update. Fog affects gamma only for a 640 by 480 view at the origin with at most one
// player view. A gamma below 0.1 becomes 1.
// @retail 0x12a50
void frame_apply_parameters(s_render_frame_parameters const *parameters)
{
    g_frame_parameters = *parameters;
    depth_value_store(&g_render_near_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.lo * 16777215.0f);
    depth_value_store(&g_render_far_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.hi * 16777215.0f);
    if (g_render_clip_distances.lo == 0.0f) g_render_clip_distances.lo = *(real const *)&g_render_default_near_clip;
    if (g_render_clip_distances.hi == 0.0f) g_render_clip_distances.hi = *(real const *)&g_render_default_far_clip;
    real lower_bound = *(real const *)&g_render_default_near_clip;
    if (g_timed_effect_globals && g_timed_effect_globals->near_clip_distance > 0.0f) lower_bound = g_timed_effect_globals->near_clip_distance;
    g_render_clip_distances.lo = lower_bound;
    real upper_bound = *(real const *)&g_render_default_far_clip;
    if (g_timed_effect_globals && g_timed_effect_globals->far_clip_distance > 0.0f) upper_bound = g_timed_effect_globals->far_clip_distance;
    g_render_clip_distances.hi = upper_bound;
    visibility_slots_begin_frame();
    geometry_cache_update();
    texture_cache_update_frame();
    render_targets_update();
    if (g_frame_buffers_need_rebuild && (g_render_frame_count & 1))
    {
        frame_buffers_release();
        frame_buffers_create();
        g_frame_buffers_need_rebuild = false;
    }
    g_render_state_cache[_render_state_dxt1_noise_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_DXT1NOISEENABLE, 0);
    real gamma = g_timed_effect_globals->screen_gamma;
    if (g_fog_gamma_weight > 0.0f && g_frame_storage.left == 0 && g_frame_storage.top == 0 &&
        g_frame_storage.right == 640 && g_frame_storage.bottom == 480 && g_render_player_view_count <= 1)
    {
        real weight = g_fog_gamma_weight > 1.0f ? 1.0f : g_fog_gamma_weight;
        gamma += (g_fog_gamma - gamma) * weight;
    }
    if (gamma < 0.1f) gamma = 1.0f;
    if (g_render_current_gamma != gamma)
    {
        D3DGAMMARAMP ramp;
        for (long i = 0; i < 256; ++i)
        {
            byte value = (byte)(long)(pow(i * (1.0f / 255.0f), gamma) * 255.0f);
            ramp.red[i] = value;
            ramp.green[i] = value;
            ramp.blue[i] = value;
        }
        D3DDevice_SetGammaRamp(D3DSGR_IMMEDIATE, &ramp);
        g_render_current_gamma = gamma;
    }
    g_485a45 = false;
    g_object_shadows_rendering = false;
    g_vertex_compression_constants_set = true;
    g_effect_sprite_constants_stale = true;
    light_samples_update();
}

bool render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);
real vector3f_normalize_get_length(vector3f *vector);
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);

// Draws the visible part of a light source as 16 growing layers, which look like rays.
// @retail 0x46ea0
void lens_flare_draw_glow(long tag, point3f const *position)
{
    vector3f direction;
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    vector3d_from_points3d(&g_frame_storage.camera.position, position, &direction);
    vector3f_normalize_get_length(&direction);
    real dot = dot3f_kij(&direction, &g_frame_storage.camera.forward);
    real strength = PIN((dot - 0.7071067690849304f) * 3.4142134189605713f, 0.0f, 1.0f);
    real scale = g_frame_storage.camera.far_distance / dot;
    point3f projected;
    for (long axis = 0; axis < 2; ++axis)
        projected.n[axis] = direction.n[axis] * scale + g_frame_storage.camera.position.n[axis];
    projected.z = direction.k * scale + g_frame_storage.camera.position.z;
    real screen[4], extent[2];
    if (!render_project_sphere_to_screen(&projected, *(real *)(definition + 0x10), screen, extent)) return;
    screen[0] = (real)floor(screen[0] + 0.5f);
    real center_y = (real)floor(screen[1] + 0.5f);
    real bounds[4];
    bounds[0] = screen[0] - 32.0f;
    bounds[2] = center_y - 32.0f;
    bounds[1] = screen[0] + 32.0f;
    bounds[3] = center_y + 32.0f;
    real filter_bounds[4];
    memcpy(filter_bounds, bounds, sizeof(filter_bounds));
    if (!((real)(short)g_frame_storage.right > filter_bounds[0] && (real)(short)g_frame_storage.bottom > filter_bounds[2] &&
        filter_bounds[1] > (real)(short)g_frame_storage.left && filter_bounds[3] > (real)(short)g_frame_storage.top)) return;
    vertex_shader_select_global(10);
    vertex_shader_apply(g_shader_storage.binding_cache);
    device_state_write_cached(D3DRS_CULLMODE, 0x901);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1000000);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, 0x207);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1100;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    texture_stages_apply();
    D3DDevice::Begin(D3DPT_TRIANGLEFAN);
    D3DDevice::SetVertexData4f(0, bounds[0], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData4f(0, bounds[1], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData4f(0, bounds[1], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData4f(0, bounds[0], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice::End();
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    vertex_shader_select_global(10);
    vertex_shader_apply(g_shader_storage.binding_cache);
    texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x34), 0, 0, 0.0f);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 2);
    sampler_state_write(0, D3DTSS_MINFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, 2);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0x901);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1000000);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 2);
    device_state_write_cached(D3DRS_ZFUNC, 0x203);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 1;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18200000;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x200c0;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1c;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    texture_stages_apply();
    D3DDevice::Begin(D3DPT_TRIANGLEFAN);
    D3DDevice::SetVertexData2s(3, 0, 0);
    D3DDevice::SetVertexData4f(0, bounds[0], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData2s(3, 1, 0);
    D3DDevice::SetVertexData4f(0, bounds[1], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData2s(3, 1, 1);
    D3DDevice::SetVertexData4f(0, bounds[1], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice::SetVertexData2s(3, 0, 1);
    D3DDevice::SetVertexData4f(0, bounds[0], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice::End();
    lens_flare_capture_mask(16, filter_bounds);
    lens_flare_capture_mask(17, filter_bounds);
    short filtered = lens_flare_blur_mask(16, 17, 4);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    vertex_shader_select_global(10);
    vertex_shader_apply_current();
    texture_stage_bind_render_target(0, filtered);
    texture_stage_state_write_direct(0, D3DTSS_ADDRESSU, 3);
    texture_stage_state_write_direct(0, D3DTSS_ADDRESSV, 3);
    texture_stage_state_write_direct(0, D3DTSS_MAGFILTER, 2);
    texture_stage_state_write_direct(0, D3DTSS_MINFILTER, 2);
    texture_stage_state_write_direct(0, D3DTSS_MIPFILTER, 2);
    texture_stage_state_write_direct(0, D3DTSS_MAXANISOTROPY, 0);
    texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
    texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
    texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
    texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0x901);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, 0x302);
    device_state_write_cached(D3DRS_DESTBLEND, 1);
    device_state_write_cached(D3DRS_BLENDOP, 0x8006);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, 0x207);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 2;
    g_render_pixel_shader_definition.PSConstant0[0] = 0xb0b080;
    g_render_pixel_shader_definition.PSConstant1[0] = 0xffffff;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x48200000;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
    g_render_pixel_shader_definition.PSRGBInputs[1] = 0x3c011c02;
    g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc080000;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1400;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    real opacity = 1.0f - g_frame_storage.alpha;
    opacity = opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f : opacity;
    strength *= opacity;
    for (short i = 0; i < 16; ++i)
    {
        real offset = (i / 16.0f) * 80.0f - 4.0f;
        texture_stages_apply();
        D3DDevice::Begin(D3DPT_TRIANGLEFAN);
        D3DDevice::SetVertexData4f(9, 0.0f, 0.0f, 0.0f, strength / (i + 1));
        D3DDevice::SetVertexData2s(3, 0, 0);
        D3DDevice::SetVertexData4f(0, bounds[0] - offset, bounds[2] - offset, 16777215.0f, 16777215.0f);
        D3DDevice::SetVertexData2s(3, 1, 0);
        D3DDevice::SetVertexData4f(0, bounds[1] + offset, bounds[2] - offset, 16777215.0f, 16777215.0f);
        D3DDevice::SetVertexData2s(3, 1, 1);
        D3DDevice::SetVertexData4f(0, bounds[1] + offset, bounds[3] + offset, 16777215.0f, 16777215.0f);
        D3DDevice::SetVertexData2s(3, 0, 1);
        D3DDevice::SetVertexData4f(0, bounds[0] - offset, bounds[3] + offset, 16777215.0f, 16777215.0f);
        D3DDevice::End();
    }
}


extern long g_first_person_geometry_count, g_first_person_light_count;


struct s_render_part_context;
void render_queue_add_visible_part(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask);
__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);
s_index_cache_storage g_first_person_light_cache;
bool visible_geometry_part_is_visible(dword const *mask, short index, long part_index);

// Queues the marked parts of the visible entries of a level, each with its material. Entries of the first
// person view are only noted in their own lists.
// @retail 0x44ac0
void __stdcall visible_entries_queue_marked_parts(long group, dword selection_mask, long level)
{
    long end = g_material_records_storage.positions.previous;
    if (group) end = g_material_records_storage.positions.current;
    end = (word)end;
    long begin;
    if (!group) begin = 0; else begin = (word)g_material_records_storage.positions.previous;
    for (long index = begin; index < end; ++index)
    {
        s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
        if (entry->render_flags & 0x400)
        {
            if (!group)
            {
                if (g_first_person_geometry_count < 32)
                    ((word *)((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[7].values)[g_first_person_geometry_count++] = (word)index;
            }
            else
            {
                long count = g_first_person_light_cache.records.blocks[g_first_person_light_count].count;
                if (count < 32)
                {
                    g_first_person_light_cache.records.blocks[g_first_person_light_count].entries[count] = *entry;
                    ++g_first_person_light_cache.records.blocks[g_first_person_light_count].count;
                }
            }
            continue;
        }
        if (!((entry->render_flags & selection_mask) & 0x1fffff) ||
            ((entry->flags >> 4) & 0x1f) != level || !(entry->render_flags & 1) ||
            entry->draw_context[0xa] <= 0u) continue;
        byte weight = g_material_records_storage.positions.weights[index];
        long transform_index = entry->flags & 0xf;
        byte material_index = g_material_records_storage.positions.material_indices[(short)index];
        long material = NONE;
        if (material_index != 0xff) material = g_material_records_storage.positions.materials[material_index];
        byte *geometry = (byte *)visible_geometry_get_section_data((short)index, (bool)((entry->render_flags >> 12) & 1), false);
        if (!geometry) continue;
        for (long part = 0; part < *(long *)geometry; ++part)
        {
            byte context[0x2c];
            if (visible_part_get_sort_info((short)index, context, (short)part, (short)transform_index) &&
                visible_geometry_part_is_visible(*(dword const **)(entry->draw_context + 4), (short)index, part))
            {
                long chosen = *(long *)context;
                if (material != NONE) chosen = material;
                if (chosen != NONE)
                    render_queue_add_visible_part(index, part, group, weight,
                        (s_render_part_context *)context, chosen, level != 31, ~0UL, 0);
            }
        }
    }
}



extern byte g_lens_flare_depth_test_enabled;
struct s_saved_lens_flare { long tag; point3f position; };
/* Up to four flares can have their glow drawn after the additive pass. */
struct s_saved_lens_flare_list
{
    s_saved_lens_flare records[4];
    dword count;
};
extern s_saved_lens_flare_list g_lens_flare_glow_list;
struct s_lens_flare_record;
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record);
void lens_flare_draw_glow(long tag, point3f const *position);

// Draws all lens flares of the view with added color, then the glow of the few that have one.
// @retail 0x2df00
void lens_flares_render_additive()
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    surface_select_with_viewport(g_frame_storage.mode, 0, true);
    render_state_set_stencil_mode(0);
    apply_stipple_opacity(1.0f);
    g_render_state_cache[_render_state_cull_mode] = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_render_state_cache[_render_state_color_write_mask] = 0x10101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
    g_render_state_cache[_render_state_alpha_blend_enabled] = 1; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
    g_render_state_cache[_render_state_source_blend] = 0x302; D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x302);
    g_render_state_cache[_render_state_destination_blend] = 1; D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
    g_render_state_cache[_render_state_blend_operation] = 0x8006; D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
    g_render_state_cache[_render_state_alpha_test_enabled] = 0; D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_render_state_cache[D3DRS_ZENABLE] = 0; D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
    g_render_state_depth_function = 0x203; D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
    g_render_state_depth_write_enabled = 0; D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
    g_render_state_cache[_render_state_depth_bias] = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
    g_texture_stage_storage.textures[1][0] = NULL;
    g_texture_stage_storage.textures[1][1] = NULL;
    g_texture_stage_storage.textures[1][2] = NULL;
    g_texture_stage_storage.textures[1][3] = NULL;
    texture_stages_apply();
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    dword *fields = (dword *)&g_render_pixel_shader_definition;
    fields[0xd8 / 4] = 1;
    fields[0xd4 / 4] = 0x11002;
    fields[0x88 / 4] = 0x8081524;
    fields[0xb4 / 4] = 0xc5;
    fields[0x8c / 4] = 0xc0c0408;
    fields[0xb8 / 4] = 0xd4;
    fields[0x20 / 4] = 0x50f0004;
    fields[0x24 / 4] = 0xc0d1400;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    select_shader_slot_default(10);
    vertex_shader_apply(g_shader_storage.binding_cache);
    g_lens_flare_depth_test_enabled = false;
    g_lens_flare_glow_list.count = 0;
    visibility_slots_draw(g_render_view_storage.view_context.player_index, 0xf, NULL, 0, false, (visibility_draw_callback)lens_flare_render);
    for (long i = 0; i < (long)g_lens_flare_glow_list.count; ++i)
        lens_flare_draw_glow(g_lens_flare_glow_list.records[i].tag, &g_lens_flare_glow_list.records[i].position);
}

struct s_sprite_strip_point
{
    point3f position;
    real half_width;
    real half_height;
    dword color;
};
void sprite_strip_get_segment_midpoint(s_sprite_strip_point const *a, bool perspective, s_sprite_strip_point *out);
bool render_project_displacement(vector3f const *direction, point3f const *point, s_camera const *camera,
    point2f const *scale, bool perspective, bool negate, point2f *out);
bool __stdcall depth_ramp_set_pixel_shader(byte const *configuration, real low, real high, long mode,
    bool center, bool shift, bool clip, bool skip_state, real *depth_out);
void texture_stage_set_sampler_flags(short stage, byte flags);

/* Each texture stage uses two rows of vertex constants, one for u and one for v. */
struct s_texture_stage_transform
{
    struct { real x, y, z, w; } rows[2];
};

// Draws sprites at the points or at segment midpoints aligned with the projected segments. Returns false
// if the bitmap request is pending. Filtered sprites draw only when the depth ramp changes their depth.
// @retail 0x4f7e0
bool __stdcall sprite_strip_draw(long tag, s_sprite_strip_point const *points, long count, long bitmap,
    real cosine, real sine, bool segments, bool perspective, bool filtered)
{
    point2f rotations[256];
    s_sprite_strip_point midpoints[256];
    if (filtered)
    {
        if (!g_sprite_render_state_dirty)
        {
            device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
        }
        g_sprite_render_state_dirty = true;
    }
    else
        sprite_set_default_states();
    short stage = filtered ? 1 : 0;
    bool skip = tag != NONE ? texture_stage_try_typed_bitmap(stage, tag, 0, 1, bitmap) :
        texture_stage_try_tag_bitmap(*(long *)(g_render_globals_definition + 0x34), stage, bitmap);
    if (!skip)
    {
        texture_stage_set_sampler_flags(stage, 0);
        if (segments)
        {
            long i = 0;
            long total = count - 1;
            for (; i < total; ++i)
            {
                sprite_strip_get_segment_midpoint(points + i, segments && perspective, midpoints + i);
                vector3f direction;
                vector3d_from_points3d(&points[i].position, &points[i + 1].position, &direction);
                normalize_inline(&direction);
                point2f screen;
                if (render_project_displacement(&direction, &midpoints[i].position, &g_render_view_storage.projection.camera, &g_render_view_storage.projection.scale, true, true, &screen))
                {
                    rotations[i].x = (real)cos(atan2(screen.y, screen.x));
                    rotations[i].y = (real)sin(atan2(screen.y, screen.x));
                }
                else
                {
                    rotations[i].x = 1.0f;
                    rotations[i].y = 0.0f;
                }
            }
            points = midpoints;
            count = total;
        }
        else
        {
            for (long i = 0; i < count; ++i)
            {
                rotations[i].x = cosine;
                rotations[i].y = sine;
            }
        }
        for (long i = 0; i < count; ++i)
        {
            if (filtered)
            {
                vector3f delta;
                vector3d_from_points3d(&points[i].position, &g_render_view_storage.camera.position, &delta);
                point3f position = points[i].position;
                real depth = 0.0f - basis_dot_xzy(&delta, &g_render_view_storage.camera.forward);
                real radius = points[i].half_height;
                real low = PIN(depth - radius, g_render_view_storage.camera.near_distance, g_render_view_storage.camera.far_distance);
                real high = PIN(depth + radius, g_render_view_storage.camera.near_distance, g_render_view_storage.camera.far_distance);
                if (high > low && depth != 0.0f)
                {
                    real adjusted_depth;
                    if (depth_ramp_set_pixel_shader((byte const *)NONE, low, high, 0, true, true, true, false, &adjusted_depth) && depth != adjusted_depth)
                    {
                        real scale = (adjusted_depth / depth) * 0.0f + 1.0f;
                        real shift = 0.0f - (depth - adjusted_depth) * points[i].half_height;
                        point_offset_along_vector(&points[i].position, &delta, shift, &position);
                        vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x84), 0);
                        vertex_shader_apply(g_shader_storage.binding_cache);
                        texture_stages_apply();
                        s_texture_stage_transform transforms[4];
                        transforms[0].rows[0].x = 1.0f;
                        transforms[0].rows[0].y = 0.0f;
                        transforms[0].rows[0].z = 0.0f;
                        transforms[0].rows[0].w = 0.0f;
                        transforms[0].rows[1].x = 0.0f;
                        transforms[0].rows[1].y = 1.0f;
                        transforms[0].rows[1].z = 0.0f;
                        transforms[0].rows[1].w = 0.0f;
                        transforms[1].rows[0].x = 1.0f;
                        transforms[1].rows[0].y = 0.0f;
                        transforms[1].rows[0].z = 0.0f;
                        transforms[1].rows[0].w = 0.0f;
                        transforms[1].rows[1].x = 0.0f;
                        transforms[1].rows[1].y = 1.0f;
                        transforms[1].rows[1].z = 0.0f;
                        transforms[1].rows[1].w = 0.0f;
                        transforms[2].rows[0].x = 1.0f;
                        transforms[2].rows[0].y = 0.0f;
                        transforms[2].rows[0].z = 0.0f;
                        transforms[2].rows[0].w = 0.0f;
                        transforms[2].rows[1].x = 0.0f;
                        transforms[2].rows[1].y = 1.0f;
                        transforms[2].rows[1].z = 0.0f;
                        transforms[2].rows[1].w = 0.0f;
                        transforms[3].rows[0].x = 1.0f;
                        transforms[3].rows[0].y = 0.0f;
                        transforms[3].rows[0].z = 0.0f;
                        transforms[3].rows[0].w = 0.0f;
                        transforms[3].rows[1].x = 0.0f;
                        transforms[3].rows[1].y = 1.0f;
                        transforms[3].rows[1].z = 0.0f;
                        transforms[3].rows[1].w = 0.0f;
                        D3DDevice_SetVertexShaderConstant(-78, transforms, 8);
                        real width = points[i].half_width > points[i].half_height ? points[i].half_width : points[i].half_height;
                        sprite_draw_at_depth(&position, adjusted_depth, width * scale, points[i].half_height * scale,
                            rotations[i].x, rotations[i].y, points[i].color);
                    }
                }
            }
            else
            {
                real const &span = points[i].half_width;
                real const &radius = points[i].half_height;
                real width = span > radius ? span : radius;
                sprite_draw(&points[i].position, width, radius,
                    rotations[i].x, rotations[i].y, points[i].color);
            }
        }
    }
    return !skip;
}


bool __stdcall depth_ramp_set_pixel_shader(byte const *configuration, real low, real high, long mode,
    bool center, bool shift, bool clip, bool skip_state, real *depth_out);
void texture_stages_apply_all();

PRIVATE inline real clamp_callback(real x, real low, real high);

// Draws a layer of a weather tag over the view from three moving textures, within its depth range.
// @retail 0x37a60
bool __stdcall weather_layer_draw(void *context)
{
    long view_span_x = (short)g_frame_storage.right - (short)g_frame_storage.left;
    long view_span_y = (short)g_frame_storage.bottom - (short)g_frame_storage.top;
    byte *input = (byte *)context;
    byte *view = input + g_frame_storage.index * 0xb8;
    real const *extents = (real const *)(view + 0x134);
    struct s_filter_vertex { real x, y; byte unknown08[0x10]; point2f coordinates[3]; };
    s_filter_vertex vertices[4];
    point2f const corners[4] =
    {
        {-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}
    };
    long i = 0;
    while (i < 3)
    {
        vertices[0].coordinates[i].x = extents[i] * corners[0].x;
        vertices[0].coordinates[i].y = extents[i] * corners[0].y;
        vertices[1].coordinates[i].x = extents[i] * corners[1].x;
        vertices[1].coordinates[i].y = extents[i] * corners[1].y;
        vertices[2].coordinates[i].x = extents[i] * corners[2].x;
        vertices[2].coordinates[i].y = extents[i] * corners[2].y;
        vertices[3].coordinates[i].x = extents[i] * corners[3].x;
        vertices[3].coordinates[i].y = extents[i] * corners[3].y;
        ++i;
    }
    long layer = 0;
    real const *strength = (real const *)(input + 0x48);
    while (layer < 3)
    {
        byte const *row = view + layer * 8;
        real constants[4];
        constants[0] = *(real const *)(row + 0x11c) * *strength;
        constants[1] = *(real const *)(row + 0x120) * *strength;
        constants[2] = 0.0f;
        constants[3] = 0.0f;
        D3DDevice_SetVertexShaderConstantFast(-75 + layer++, constants, 1);
        ++strength;
    }
    byte configuration[0x34];
    real gain = *(real *)(view + 0x14c) * *(real *)(view + 0x148);
    real red = *(real *)(view + 0xec) * gain;
    real green = *(real *)(view + 0xf0) * gain;
    real blue = *(real *)(view + 0xf4) * gain;
    configuration[0] = true;
    *(real *)(configuration + 4) = 0.0f;
    *(real *)(configuration + 8) = clamp_callback(red, 0.0f, 1.0f);
    *(real *)(configuration + 0xc) = 0.0f;
    *(real *)(configuration + 0x10) = 0.0f;
    *(real *)(configuration + 0x14) = clamp_callback(green, 0.0f, 1.0f);
    *(real *)(configuration + 0x18) = 0.0f;
    *(real *)(configuration + 0x1c) = 0.0f;
    *(real *)(configuration + 0x20) = clamp_callback(blue, 0.0f, 1.0f);
    *(real *)(configuration + 0x24) = 0.0f;
    *(real *)(configuration + 0x28) = PIN(*(real *)(input + 0x98), 0.0f, 1.0f);
    *(real *)(configuration + 0x2c) = PIN(*(real *)(input + 0x9c), 0.0f, 1.0f);
    *(real *)(configuration + 0x30) = PIN(*(real *)(input + 0xa0), 0.0f, 1.0f);
    real depth;
    if (depth_ramp_set_pixel_shader(configuration, *(real *)(input + 0x80), *(real *)(input + 0x84), 3,
        false, false, true, true, &depth))
    {
        real ratio = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
        real z = ((ratio * depth - ratio * g_render_clip_distances.lo) / depth) * 16777215.0f;
        if (z < 0.0f) z = 0.0f;
        else if (z > 16777215.0f) z = 16777215.0f;
        real w = (depth / g_render_clip_distances.hi) * 16777215.0f;
        if (w < 0.0f) w = 0.0f;
        else if (w > 16777215.0f) w = 16777215.0f;
        real x = (real)(short)g_frame_storage.left;
        real y = (real)(short)g_frame_storage.top;
        g_render_shader_state_dirty = true;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        vertices[0].x = x - 0.5f; vertices[0].y = y - 0.5f;
        vertices[1].x = (real)view_span_x + x - 0.5f; vertices[1].y = y - 0.5f;
        vertices[2].x = x - 0.5f; vertices[2].y = (real)view_span_y + y - 0.5f;
        vertices[3].x = (real)view_span_x + x - 0.5f; vertices[3].y = (real)view_span_y + y - 0.5f;
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        texture_stage_bind_render_target(0, 3);
        sampler_state_write(0, D3DTSS_ADDRESSU, 3);
        sampler_state_write(0, D3DTSS_ADDRESSV, 3);
        sampler_state_write(0, D3DTSS_ADDRESSW, 3);
        sampler_state_write(0, D3DTSS_MAGFILTER, 1);
        sampler_state_write(0, D3DTSS_MINFILTER, 1);
        sampler_state_write(0, D3DTSS_MIPFILTER, 0);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 1);
        device_state_write_cached(D3DRS_ALPHAFUNC, 0x204);
        device_state_write_cached(D3DRS_ALPHAREF, 0);
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_STENCILENABLE, 0);
        device_state_write_cached(D3DRS_ZENABLE, depth > g_frame_storage.camera.near_distance ? 2 : 0);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
        device_state_write_cached(D3DRS_ZFUNC, 0x203);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        long stage = 1;
        while (stage <= 3)
        {
            texture_stage_bind_tag_bitmap(*(long *)(input + 4 + (stage - 1) * 8), 0, (short)stage, 0.0f);
            sampler_state_write(stage, D3DTSS_ADDRESSU, 1);
            sampler_state_write(stage, D3DTSS_ADDRESSV, 1);
            sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
            sampler_state_write(stage, D3DTSS_MINFILTER, 2);
            sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
            sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
            sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
            sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
            sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
            sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
            ++stage;
        }
        texture_stages_apply_all();
        vertex_shader_select_global_variant(0, 0, 0x15);
        vertex_shader_apply(g_shader_storage.binding_cache);
        D3DDevice_Begin((D3DPRIMITIVETYPE)9);
        D3DDevice_SetVertexData2f(1, vertices[0].x, vertices[0].y);
        D3DDevice_SetVertexData2f(2, vertices[0].coordinates[0].x, vertices[0].coordinates[0].y);
        D3DDevice_SetVertexData2f(3, vertices[0].coordinates[1].x, vertices[0].coordinates[1].y);
        D3DDevice_SetVertexData2f(4, vertices[0].coordinates[2].x, vertices[0].coordinates[2].y);
        D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[0].x, vertices[0].y, z, w);
        D3DDevice_SetVertexData2f(1, vertices[1].x, vertices[1].y);
        D3DDevice_SetVertexData2f(2, vertices[1].coordinates[0].x, vertices[1].coordinates[0].y);
        D3DDevice_SetVertexData2f(3, vertices[1].coordinates[1].x, vertices[1].coordinates[1].y);
        D3DDevice_SetVertexData2f(4, vertices[1].coordinates[2].x, vertices[1].coordinates[2].y);
        D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[1].x, vertices[1].y, z, w);
        D3DDevice_SetVertexData2f(1, vertices[2].x, vertices[2].y);
        D3DDevice_SetVertexData2f(2, vertices[2].coordinates[0].x, vertices[2].coordinates[0].y);
        D3DDevice_SetVertexData2f(3, vertices[2].coordinates[1].x, vertices[2].coordinates[1].y);
        D3DDevice_SetVertexData2f(4, vertices[2].coordinates[2].x, vertices[2].coordinates[2].y);
        D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[2].x, vertices[2].y, z, w);
        D3DDevice_SetVertexData2f(1, vertices[3].x, vertices[3].y);
        D3DDevice_SetVertexData2f(2, vertices[3].coordinates[0].x, vertices[3].coordinates[0].y);
        D3DDevice_SetVertexData2f(3, vertices[3].coordinates[1].x, vertices[3].coordinates[1].y);
        D3DDevice_SetVertexData2f(4, vertices[3].coordinates[2].x, vertices[3].coordinates[2].y);
        D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertices[3].x, vertices[3].y, z, w);
        D3DDevice_End();
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
        D3DDevice_SetPixelShader(0);
    }
    return true;
}


struct s_exposure_state
{
    real range[6];
    real *histogram;
    long index;
    dword frame_count;
};
real g_exposure_histogram_table[256];
__declspec(noinline) void exposure_update(s_exposure_state *state, real *histogram, short mode);
void __stdcall render_filter_bloom(real passes, real distortion, real strength, real falloff,
    real scale, bool blend, bool preserve);
bool render_view_is_full_screen();
real scenario_ramp_evaluate_current(long index);
bool frame_mode_omits_screen_effects();

// Applies scenario effects to an unscaled full-screen view outside depth layers. Each effect needs
// at least one nonzero weight from its two scenario ramps.
PRIVATE __forceinline void draw_filter_entries()
{
    if (g_scenario && !frame_mode_omits_screen_effects() && !g_frame_storage.scaled && !g_render_current_depth_layer.mode && render_view_is_full_screen())
    {
        real weights[4];
        s_filter_vector grid[4];

        grid[0].x = (real)g_render_view_storage.camera.left; grid[0].y = (real)g_render_view_storage.camera.top;
        grid[1].x = (real)g_render_view_storage.camera.right; grid[1].y = (real)g_render_view_storage.camera.top;
        grid[2].x = (real)g_render_view_storage.camera.left; grid[2].y = (real)g_render_view_storage.camera.bottom;
        grid[3].x = (real)g_render_view_storage.camera.right; grid[3].y = (real)g_render_view_storage.camera.bottom;
        grid[0].z = 0.0f; grid[0].w = 0.0f;
        grid[1].z = 1.0f; grid[1].w = 0.0f;
        grid[2].z = 0.0f; grid[2].w = 1.0f;
        grid[3].z = 1.0f; grid[3].w = 1.0f;

        for (long i = 0; i < *(long *)((byte *)g_scenario + 0x3d0); ++i)
        {
            byte *entry = *(byte **)((byte *)g_scenario + 0x3d4) + i * 0x24;
            if (*(long *)(entry + 0x14) != NONE &&
                (*(short *)(entry + 0x20) != NONE || *(short *)(entry + 0x22) != NONE))
            {
                weights[0] = 0.0f; weights[1] = 0.0f; weights[2] = 0.0f; weights[3] = 0.0f;
                if (*(short *)(entry + 0x20) != NONE)
                    weights[0] = scenario_ramp_evaluate_current(*(short *)(entry + 0x20));
                if (*(short *)(entry + 0x22) != NONE)
                    weights[1] = scenario_ramp_evaluate_current(*(short *)(entry + 0x22));
                if (weights[0] != 0.0f || weights[1] != 0.0f)
                    screen_effect_draw(*(long *)(entry + 0x14), weights, 2, 2, grid);
            }
        }
    }
}

// Updates exposure when available. The blur flag enables bloom and the finish flag adds lens flares
// after the scenario's screen effects.
// @retail 0x13870
void __stdcall screen_effects_draw(bool finish, bool blur)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    if (g_frame_storage.state)
    {
        g_frame_storage.state->index = g_frame_storage.index;
        exposure_update(g_frame_storage.state, g_exposure_histogram_table, 0);
    }
    s_exposure_state *state = g_frame_storage.state;
    if (blur)
    {
        real strength = 0.0f;
        real extra = 0.0f;
        real distortion = 0.9f;
        bloom_get_current_settings(&strength, &extra);
        if (state)
            distortion = (1.0f - (1.0f - state->range[4])) * 0.9f;
        if (strength > 0.0f)
        {
            real scaled = (extra + 1.0f) * strength * 0.5f;
            strength = PIN(scaled, 0.0f, 1.0f);
            if (g_render_view_storage.view_context.blend > 0.0f)
            {
                distortion = (g_render_view_storage.view_context.distortion - distortion) * g_render_view_storage.view_context.blend + distortion;
                strength = (g_render_view_storage.view_context.strength - strength) * g_render_view_storage.view_context.blend + strength;
            }
            render_filter_bloom(3.992000102996826f, distortion, strength, 0.25f, 0.0f, true, g_frame_parameters.mode == 6);
        }
    }
    draw_filter_entries();
    if (finish) lens_flares_render_additive();
}


struct s_tag_data;
real tag_function_evaluate_fraction(void const *function, real input, real range);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
dword tag_function_get_packed_color(s_tag_data const *function, real input);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color4f(color4f const *color);
void beam_get_facing_stretch(byte const *definition, byte const *state, bool facing, real time,
    real cosine, real *strength, real *horizontal, real *vertical, real *out);

PRIVATE inline real clamp_callback(real x, real low, real high)
{
    return low > x ? low : x > high ? high : x;
}
PRIVATE __forceinline real callback_curve(byte const *curve, real time, real range)
{
    if (!*(byte *const *)(curve + 4) || *(long const *)curve <= 0) return 0.0f;
    real value = tag_function_evaluate_fraction(curve, time, range);
    byte *data = *(byte **)(curve + 4);
    if (!(data[1] & 0xf0))
    {
        real low = *(real *)(data + 4);
        real high = *(real *)(data + 8);
        value = low + (high - low) * clamp_callback(value, 0.0f, 1.0f);
    }
    return value;
}

// Draws a queued light beam: rows of sprites whose width, color and opacity follow curves.
// @retail 0x4f010
void __stdcall light_beam_draw(void *payload)
{
    s_sprite_strip_point points[256];
    s_light_beam_request *state = (s_light_beam_request *)payload;
    if (state->b == NONE) return;
    byte *definition = g_tag_instances[state->b & 0xffff].bytes;
    s_tag_array const *groups = (s_tag_array const *)(definition + 8);
    if (groups->count <= 0) return;
    real fade = 1.0f;
    vector3f direction;
    direction.i = g_render_view_storage.camera.position.x - state->position.x;
    direction.j = g_render_view_storage.camera.position.y - state->position.y;
    direction.k = g_render_view_storage.camera.position.z - state->position.z;
    real distance = vector3f_normalize_get_length(&direction);
    if (*(real *)(definition + 4) > *(real *)definition)
    {
        if (0.0f > ((*(real *)(definition + 4) - distance) / (*(real *)(definition + 4) - *(real *)definition))) fade = 0.0f;
        else if (((*(real *)(definition + 4) - distance) / (*(real *)(definition + 4) - *(real *)definition)) > 1.0f) fade = 1.0f;
        else fade = ((*(real *)(definition + 4) - distance) / (*(real *)(definition + 4) - *(real *)definition));
    }
    fade *= state->width;
    if (!(fade > 0.0f)) return;
    g_sprite_render_state_dirty = true;
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    for (long group = 0; group < groups->count; ++group)
    {
        byte *entry = (byte *)groups->address + group * 0x98;
        if (*(long *)(entry + 0xc) > 0)
        {
            bool filtered = (bool)((*(dword *)entry >> 3) & 1);
            real facing = fabsf(dot3f(&direction, &state->first));
            real angle = clamp_callback(1.0f - facing, 0.0f, 1.0f);
            real time = 1.0f - tag_function_evaluate_fraction(entry + 0x30, angle, 0.0f);
            long count = *(long *)(entry + 0xc);
            real strength = 0.0f, horizontal = 1.0f, vertical = 0.0f;
            real output[2] = {1.0f, 1.0f};
            byte *positions = NULL;
            real step = 1.0f / (real)(count - 1);
            real multiplier = 1.0f, start = 1.0f, inverse = 1.0f, offset = 0.0f;
            s_tag_array const *samples = (s_tag_array const *)(entry + 0x60);
            if (samples->count == count) positions = (byte *)samples->address;
            if (*(dword *)(entry + 0x5c) & 1)
            {
                real first = tag_function_evaluate((s_tag_data *)(entry + 0x18), 0.0f, time);
                real second = tag_function_evaluate((s_tag_data *)(entry + 0x18), 1.0f, time);
                if (second > first)
                {
                    real minimum = second * (1.0f / 256.0f);
                    first = first > minimum ? first : minimum;
                }
                else
                {
                    real minimum = first * (1.0f / 256.0f);
                    second = second > minimum ? second : minimum;
                }
                if (!(fabs(first) < 0.0001f))
                {
                    real ratio = second / first;
                    multiplier = (real)pow(ratio, step);
                }
                start = first;
                if (!(fabs(first - second) < 0.0001f)) inverse = 1.0f / (second - first);
                offset = 0.0f - first * inverse;
            }
            for (long i = 0; i < *(long *)(entry + 0xc); ++i)
            {
                real position;
                if (*(dword *)(entry + 0x5c) & 2) position = (real)i * step;
                else if (*(dword *)(entry + 0x5c) & 1)
                {
                    position = inverse * start + offset;
                    start *= multiplier;
                }
                else if (positions)
                    position = (1.0f - time) * *(real *)(positions + i * 8) +
                        *(real *)(positions + i * 8 + 4) * time;
                else position = 0.0f;
                real length = state->scale * callback_curve(entry + 0x10, position, time);
                real width = state->scale * callback_curve(entry + 0x18, position, time);
                real opacity = callback_curve(entry + 0x20, position, time);
                beam_get_facing_stretch(entry, (byte const *)state, i == 0, position, facing, &strength, &horizontal, &vertical, output);
                real colour_time = tag_function_evaluate_fraction(entry + 0x28, position, time);
                color4f colour;
                if (*(byte **)(entry + 0x2c) && *(long *)(entry + 0x28) > 0)
                    unpack_color3f(tag_function_get_packed_color((s_tag_data *)(entry + 0x28), colour_time), (color3f *)&colour.red);
                else *(color3f *)&colour.red = *(color3f *)&g_color_argb_white->red;
                real red = state->third.i * colour.red;
                colour.red = clamp_callback(red, 0.0f, 1.0f);
                real green = state->third.j * colour.green;
                colour.green = clamp_callback(green, 0.0f, 1.0f);
                real blue = state->third.k * colour.blue;
                colour.blue = clamp_callback(blue, 0.0f, 1.0f);
                colour.alpha = clamp_callback(opacity * fade, 0.0f, 1.0f);
                point3f point;
                point_offset_along_vector(&state->position, &state->first, length, &point);
                points[i].position = point;
                points[i].half_width = width * output[0];
                points[i].half_height = width * output[1];
                points[i].color = pack_color4f(&colour);
            }
            sprite_strip_draw(*(long *)(entry + 8), points, *(long *)(entry + 0xc), 0,
                horizontal, vertical, false, false, filtered);
        }
    }
    if (!g_sprite_render_state_dirty)
    {
        device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
    }
    g_sprite_render_state_dirty = true;
}


bool __stdcall screen_quad_fill_vertices(void *destination, long unknown, void const *source);

dword __cdecl pack_alpha(real alpha);

PRIVATE __forceinline void interface_quad_set_render_states()
{
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
}

// Draws a screen quad with up to three bitmaps blended as the request says, or with a set of four colors.
// @retail 0x52040
void __stdcall interface_quad_draw(void const *request, void const *vertices)
{
    byte const *source = (byte const *)request;
    if (g_frame_storage.mode != 0) return;
    interface_quad_set_render_states();
    render_state_set_blend_mode(*(short const *)(source + 0x94));
    {
    short width = (short)(g_frame_storage.right - g_frame_storage.left);
    short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
    real *offset = *(real **)(source + 4);
    real x = offset ? offset[0] * 2.0f / width : 0.0f;
    real y = offset ? offset[1] * -2.0f / height : 0.0f;
    real inverse_x = 1.0f / width;
    real transform[20];
    transform[0] = inverse_x * 2.0f;
    transform[1] = 0.0f;
    transform[2] = 0.0f;
    transform[3] = x - (inverse_x + 1.0f);
    transform[4] = 0.0f;
    real inverse_y = 1.0f / height;
    transform[5] = inverse_y * -2.0f;
    transform[6] = 0.0f;
    transform[7] = inverse_y + y + 1.0f;
    transform[8] = 0.0f;
    transform[9] = 0.0f;
    transform[10] = 0.0f;
    transform[11] = 0.5f;
    transform[12] = 0.0f;
    transform[13] = 0.0f;
    transform[14] = 0.0f;
    transform[15] = 1.0f;
    transform[16] = *(real *)(source + 0x40);
    transform[17] = *(real *)(source + 0x44);
    transform[18] = 0.0f;
    transform[19] = 1.0f;
    real constants[24];
    constants[0] = *(real const *)(source + 0x48);
    constants[1] = *(real const *)(source + 0x4c);
    constants[2] = *(real const *)(source + 0x50);
    constants[3] = *(real const *)(source + 0x54);
    constants[4] = source[8] ? 1.0f : 0.0f;
    constants[5] = source[8] ? 0.0f : 1.0f;
    constants[6] = source[9] ? 1.0f : 0.0f;
    constants[7] = source[9] ? 0.0f : 1.0f;
    constants[8] = source[0xa] ? 1.0f : 0.0f;
    constants[9] = source[0xa] ? 0.0f : 1.0f;
    {
        real const *coordinates = *(real const *const *)(source + 0x1c);
        constants[10] = coordinates ? coordinates[0] : 0.0f;
        constants[11] = coordinates ? coordinates[1] : 0.0f;
    }
    {
        real const *coordinates = *(real const *const *)(source + 0x20);
        constants[12] = coordinates ? coordinates[0] : 0.0f;
        constants[13] = coordinates ? coordinates[1] : 0.0f;
    }
    {
        real const *coordinates = *(real const *const *)(source + 0x24);
        constants[14] = coordinates ? coordinates[0] : 0.0f;
        constants[15] = coordinates ? coordinates[1] : 0.0f;
    }
    constants[16] = *(real const *)(source + 0x28);
    constants[17] = *(real const *)(source + 0x2c);
    constants[18] = *(real const *)(source + 0x30);
    constants[19] = *(real const *)(source + 0x34);
    constants[20] = *(real const *)(source + 0x38);
    constants[21] = *(real const *)(source + 0x3c);
    constants[22] = 0.0f;
    constants[23] = 0.0f;
    D3DDevice_SetVertexShaderConstant(81, transform, 5);
    D3DDevice_SetVertexShaderConstant(86, constants, 6);
    }
    short stage = 0;
    do
    {
        byte *bitmap = *(byte **)(source + 0xc + stage * 4);
        if (!bitmap) break;
        g_texture_stage_storage.textures[1][stage] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
        int texture_height = *(short *)(bitmap + 6);
        g_texture_stage_dimensions.width[stage] = *(short *)(bitmap + 4);
        g_texture_stage_dimensions.height[stage] = texture_height;
        sampler_state_write(stage, D3DTSS_ADDRESSU, source[0x18 + stage] ? 1 : 3);
        sampler_state_write(stage, D3DTSS_ADDRESSV, source[0x18 + stage] ? 1 : 3);
        sampler_state_write(stage, D3DTSS_MAGFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, source[0x96] ? 1 : 2);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
        ++stage;
    } while (stage < 3);
    vertex_shader_select_global_variant(0, 0, 14);
    select_immediate_descriptor(36);
    vertex_shader_apply(g_shader_storage.binding_cache);
    byte const *record = *(byte const *const *)source;
    if (record)
    {
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 0x8001);
        device_state_write_cached(D3DRS_DESTBLEND, 0x302);
        device_state_write_cached(D3DRS_BLENDCOLOR, *(dword const *)(record + 0x14));
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 4);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11104;
        g_render_pixel_shader_definition.PSConstant0[0] = *(dword const *)record;
        real scaled = *(real const *)(record + 0x18) * 8.0f;
        real denominator = scaled > 1.0f ? scaled : 1.0f;
        g_render_pixel_shader_definition.PSConstant1[0] = (*(dword const *)(record + 4) & 0xffffff) | pack_alpha(1.0f / denominator);
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x12081208;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x1120e820;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x20c00;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x20c00;
        g_render_pixel_shader_definition.PSConstant0[1] = *(dword const *)record;
        g_render_pixel_shader_definition.PSConstant1[1] = *(dword const *)(record + 4);
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x6c200000;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0x3c011c02;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
        g_render_pixel_shader_definition.PSConstant0[2] = *(dword const *)record;
        g_render_pixel_shader_definition.PSConstant1[2] = *(dword const *)(record + 0xc);
        g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x0820b220;
        g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc00;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0x0c201c00 | (record[0x10] ? 0xe2 : 2);
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
        g_render_pixel_shader_definition.PSConstant0[3] = *(dword const *)(record + 8);
        g_render_pixel_shader_definition.PSConstant1[3] = *(dword const *)(record + 0x14);
        g_render_pixel_shader_definition.PSAlphaInputs[3] = 0x12201120;
        g_render_pixel_shader_definition.PSAlphaOutputs[3] = 0x4c00;
        g_render_pixel_shader_definition.PSRGBInputs[3] = 0x0c200120;
        g_render_pixel_shader_definition.PSRGBOutputs[3] = 0x4c00;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x0c180000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    }
    else if (*(void const *const *)(source + 0xc))
    {
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = (((*(void **)(source + 0x14) != 0) << 5) |
            (*(void **)(source + 0x10) != 0)) << 5 | (*(void **)(source + 0xc) != 0);
        color4f colors[3];
        color3f const *color0 = *(color3f const *const *)(source + 0x58);
        memcpy(&colors[0].red, color0 ? color0 : (color3f const *)g_color_rgb_white, sizeof(color3f));
        color3f const *color1 = *(color3f const *const *)(source + 0x60);
        memcpy(&colors[1].red, color1 ? color1 : (color3f const *)g_color_rgb_white, sizeof(color3f));
        color3f const *color2 = *(color3f const *const *)(source + 0x68);
        memcpy(&colors[2].red, color2 ? color2 : (color3f const *)g_color_rgb_white, sizeof(color3f));
        real const *alpha0 = *(real const *const *)(source + 0x84);
        colors[0].alpha = alpha0 ? *alpha0 : 1.0f;
        real const *alpha1 = *(real const *const *)(source + 0x88);
        colors[1].alpha = alpha1 ? *alpha1 : 1.0f;
        real const *alpha2 = *(real const *const *)(source + 0x8c);
        colors[2].alpha = alpha2 ? *alpha2 : 1.0f;
        g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&colors[0]);
        g_render_pixel_shader_definition.PSConstant1[0] = pack_color4f(&colors[1]);
        g_render_pixel_shader_definition.PSConstant0[1] = pack_color4f(&colors[2]);
        g_render_pixel_shader_definition.PSConstant0[4] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[5] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f((color4f *)(source + 0x70));
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x89;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x89;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8010902;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18111912;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa010804;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xac;
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1a111814;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xac;
        short count = 2;
        if (*(void const *const *)(source + 0x10))
        {
            switch (*(short const *)(source + 0x90))
            {
            case 0:
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc200920;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c201920;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc00;
                break;
            case 1:
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc090000;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc0;
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c190000;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc0;
                break;
            case 2:
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc20e920;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c20f920;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc00;
                break;
            case 3:
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc090000;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x100c0;
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c190000;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0x100c0;
                break;
            case 4:
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc090000;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x20c0;
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c190000;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc0;
                break;
            case 5:
                g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x820a920;
                g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xc00;
                g_render_pixel_shader_definition.PSRGBInputs[2] = 0x1920b820;
                g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
                g_render_pixel_shader_definition.PSAlphaInputs[3] = 0x1c1c0c0c;
                g_render_pixel_shader_definition.PSAlphaOutputs[3] = 0x24c00;
                g_render_pixel_shader_definition.PSRGBInputs[3] = 0x0;
                g_render_pixel_shader_definition.PSRGBOutputs[3] = 0x0;
                g_render_pixel_shader_definition.PSAlphaInputs[4] = 0x5c5c;
                g_render_pixel_shader_definition.PSAlphaOutputs[4] = 0x4d00;
                g_render_pixel_shader_definition.PSRGBInputs[4] = 0x0;
                g_render_pixel_shader_definition.PSRGBOutputs[4] = 0x0;
                count = 5;
                g_render_pixel_shader_definition.PSAlphaInputs[5] = 0x0;
                g_render_pixel_shader_definition.PSAlphaOutputs[5] = 0xc00;
                g_render_pixel_shader_definition.PSRGBInputs[5] = 0x1ca01da0;
                g_render_pixel_shader_definition.PSRGBOutputs[5] = 0xc00;
                break;
            }
            ++count;
        }
        if (*(void const *const *)(source + 0x14))
        {
            switch (*(short const *)(source + 0x92))
            {
            case 0:
                if (*(short const *)(source + 0x90) == 5)
                    g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c010a00 | (source[0x80] ? 4 : 0x20);
                else
                    g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c200a20;
                g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
                g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c201a20;
                g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc00;
                break;
            case 1:
                g_render_pixel_shader_definition.PSRGBInputs[count] = 0xc0a0000;
                g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc0;
                g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c1a0000;
                g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc0;
                break;
            case 2:
                g_render_pixel_shader_definition.PSRGBInputs[count] = 0xc20ea20;
                g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
                g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c20fa20;
                g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc00;
                break;
            case 3:
                g_render_pixel_shader_definition.PSRGBInputs[count] = 0xc0a0000;
                g_render_pixel_shader_definition.PSRGBOutputs[count] = 0x100c0;
                g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c1a0000;
                g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0x100c0;
                break;
            case 4:
                g_render_pixel_shader_definition.PSRGBInputs[count] = 0xc0a0000;
                g_render_pixel_shader_definition.PSRGBOutputs[count] = 0x20c0;
                g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c1a0000;
                g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc0;
                break;
            }
            ++count;
        }
        g_render_pixel_shader_definition.PSCombinerCount = 0x11100 | count;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    }
    D3DDevice::SetPixelShaderProgram(&g_render_pixel_shader_definition);
    device_state_write_cached(D3DRS_CULLMODE, 0x901);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
        *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x74), 0);
    vertex_format_select_immediate(36);
    vertex_shader_apply(g_shader_storage.binding_cache);
    texture_stages_apply();
    push_buffer_draw_vertices(20, 0, 3, 4, (t_4b220_fill)screen_quad_fill_vertices, (void *)vertices);
    D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}


// Sets the bitmap, blend mode, transform and pixel shader for drawing a contrail ribbon.
// @retail 0x52d40
void contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags)
{
    switch (*(short *)(shader + 0x24))
    {
    case 1:
        break;
    default:
        return;
    }
    bool extra_combiners = (shader[0x28] & 2) != 0;
    texture_stage_bind_tag_bitmap(tag, (short)bitmap_index, 0, 0.0f);
    sampler_state_write(0, D3DTSS_ADDRESSU, (shader[0x2e] & 2) | 1);
    sampler_state_write(0, D3DTSS_ADDRESSV, ((shader[0x2e] & 4) | 2) >> 1);
    sampler_state_write(0, D3DTSS_MAGFILTER, shader[0x2e] & 1 ? 1 : 2);
    sampler_state_write(0, D3DTSS_MINFILTER, shader[0x2e] & 1 ? 1 : 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, shader[0x2e] & 1 ? 1 : 2);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 2);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    render_state_set_blend_mode(*(short *)(shader + 0x2a));
    if (!(fabs(g_stipple_opacity - 1.0f) < 0.0001f))
    {
        D3DDevice_SetStipple(opacity_mask_for_value(1.0f));
        g_stipple_opacity = 1.0f;
    }
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
        *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x24), 0);
    real transform[12] = {1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
    if (flags & 0x20)
    {
        transform[0] = g_frame_storage.rotation[0];
        transform[1] = g_frame_storage.rotation[3];
        transform[2] = g_frame_storage.rotation[6];
        transform[3] = g_frame_storage.camera.position.x;
        transform[4] = g_frame_storage.rotation[1];
        transform[5] = g_frame_storage.rotation[4];
        transform[6] = g_frame_storage.rotation[7];
        transform[7] = g_frame_storage.camera.position.y;
        transform[8] = g_frame_storage.rotation[2];
        transform[9] = g_frame_storage.rotation[5];
        transform[10] = g_frame_storage.rotation[8];
        transform[11] = g_frame_storage.camera.position.z;
    }
    D3DDevice_SetVertexShaderConstant(78, transform, 3);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18202015;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc4;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    short count;
    if (extra_combiners)
    {
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x08080000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0x0c0c0000;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0x250c0508;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
        count = 3;
    }
    else
    {
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x08050000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc0;
        count = 1;
    }
    g_render_pixel_shader_definition.PSTextureModes = 1;
    if (!(flags & 4))
    {
        switch (*(short *)(shader + 0x2a))
        {
        case 0:
            g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c140000;
            g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc00;
            break;
        case 1: case 5:
            g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c142034;
            g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
            break;
        case 2:
            g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c14a034;
            g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
            break;
        case 3: case 4: case 6:
            g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c140000;
            g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
            break;
        case 7:
            g_render_pixel_shader_definition.PSAlphaInputs[count] = 0x1c140000;
            g_render_pixel_shader_definition.PSAlphaOutputs[count] = 0xc00;
            g_render_pixel_shader_definition.PSRGBInputs[count] = 0x0c140000;
            g_render_pixel_shader_definition.PSRGBOutputs[count] = 0xc00;
            break;
        }
        ++count;
    }
    g_render_pixel_shader_definition.PSCombinerCount = count;
    combiner_program_set(&g_render_pixel_shader_definition);
}



#include "font_cache_characters.h"

// Invalidates cached glyph entries without clearing the bitmap pixels. The loop visits four entries at a
// time to match the original's code.
// @retail 0x1f2b0
void font_render_cache_clear()
{
    if (g_glyphs_storage.active)
        for (long i = 0; i < 512; i += 4)
        {
            if ((dword)g_glyphs_storage.entries[i].character_index != 0xffffffffu)
            {
                long index = i;
                font_render_entry_clear(index);
            }
            if ((dword)g_glyphs_storage.entries[i + 1].character_index != 0xffffffffu)
            {
                long index = i + 1;
                font_render_entry_clear(index);
            }
            if ((dword)g_glyphs_storage.entries[i + 2].character_index != 0xffffffffu)
            {
                long index = i + 2;
                font_render_entry_clear(index);
            }
            if ((dword)g_glyphs_storage.entries[i + 3].character_index != 0xffffffffu)
            {
                long index = i + 3;
                font_render_entry_clear(index);
            }
        }
}



struct s_record_source;

struct s_visible_lists_view;
void visible_objects_submit_attachments(short type, s_visible_lists_view const *state);
void effects_submit_visible_parts();
void __stdcall particle_systems_queue_for_view(bool value);
void effects_submit_for_menu();
void placement_submit_visible();

// Queues attachments and marked geometry for the active group. Only group 0 resets the transparent queue
// and submits effects, depth groups and placements. The menu uses its own effects and skips particles.
// @retail 0x40e90
void render_queues_build(long mode)
{
    long mask;
    if (!mode) mask = NONE;
    else mask = mode == 2 ? 0x10 : 0x20;
    s_visible_geometry_pass *state = g_material_records_storage.positions.state;
    long group = state->active;
    if (!group)
    {
        g_render_source_storage.groups[0].count = 0;
        g_render_source_storage.groups[0].first = 0;
        g_render_source_storage.groups[0].flags = 0;
        g_transparent_queue.count = 0;
        g_transparent_queue.first_draw_index = 0;
    }
    else
    {
        g_render_source_storage.groups[1].count = 0;
        g_render_source_storage.groups[1].first = 0;
        g_render_source_storage.groups[1].flags = 0;
        g_render_source_storage.groups[2].count = 0;
        g_render_source_storage.groups[2].first = 0;
        g_render_source_storage.groups[2].flags = 0;
    }
    visible_objects_submit_attachments((short)group, (s_visible_lists_view const *)state);
    visible_entries_queue_marked_parts(group, mask, 0x1f);
    if (!group)
    {
        if (g_current_game_options->state != 3)
        {
            effects_submit_visible_parts();
            particle_systems_queue_for_view(false);
            transparent_queue_add_merged_groups();
            transparent_queue_add_single_groups(mask);
            placement_submit_visible();
        }
        else
        {
            effects_submit_for_menu();
            transparent_queue_add_merged_groups();
            transparent_queue_add_single_groups(mask);
            placement_submit_visible();
        }
    }
}



bool font_cache_character_copy_pixels(long character, void *pixels);

// Draws a character into the font bitmap, line after line. At the bottom it starts again at the top, and the
// oldest characters are taken off where the new one needs their place.
// @retail 0x1f5c0
void __stdcall font_render_cache_add_character(long character_index)
{
    word pixels[4096];
    if (font_cache_character_render_index_get(character_index) != NONE)
        return;
    s_font_character_header *header = font_cache_character_get_header(character_index);
    bool removed = false;
    if (header->width + g_glyphs_storage.cursor.fields.x > 256)
    {
        g_glyphs_storage.cursor.fields.x = 1;
        g_glyphs_storage.y += g_glyphs_storage.line_height;
        g_glyphs_storage.line_height = 0;
    }
    if (header->height + g_glyphs_storage.y > 256)
    {
        g_glyphs_storage.y = 1;
        g_glyphs_storage.cursor.fields.x = 1;
        g_glyphs_storage.line_height = 0;
        while (g_glyphs_storage.oldest != g_glyphs_storage.cursor.fields.next && font_render_entry_get(g_glyphs_storage.oldest)->position.y > 0)
        {
            removed = true;
            font_render_entry_clear(g_glyphs_storage.oldest);
            g_glyphs_storage.oldest = (g_glyphs_storage.oldest + 1) & 0x1ff;
        }
    }
    if (header->height + 1 > g_glyphs_storage.line_height)
    {
        long old_end = g_glyphs_storage.y + g_glyphs_storage.line_height;
        long new_end = g_glyphs_storage.y + header->height;
        while (g_glyphs_storage.oldest != g_glyphs_storage.cursor.fields.next
            && font_render_entry_get(g_glyphs_storage.oldest)->position.y >= old_end
            && font_render_entry_get(g_glyphs_storage.oldest)->position.y < new_end)
        {
            removed = true;
            font_render_entry_clear(g_glyphs_storage.oldest);
            g_glyphs_storage.oldest = (g_glyphs_storage.oldest + 1) & 0x1ff;
        }
        g_glyphs_storage.line_height = header->height + 1;
    }
    if ((short)((g_glyphs_storage.cursor.fields.next + 1) & 0x1ff) == g_glyphs_storage.oldest)
    {
        removed = true;
        font_render_entry_clear(g_glyphs_storage.oldest);
        g_glyphs_storage.oldest = (g_glyphs_storage.oldest + 1) & 0x1ff;
    }
    long slot = g_glyphs_storage.cursor.fields.next;
    if (character_index != NONE)
        font_character_at_index(character_index)->render_index = slot;
    font_render_entry_get(slot)->character_index = character_index;
    font_render_entry_get(slot)->position.x = g_glyphs_storage.cursor.fields.x;
    font_render_entry_get(slot)->position.y = g_glyphs_storage.y;
    font_cache_character_copy_pixels(character_index, pixels);
    long wait = 0;
    if (removed)
        wait = 1;
    long pitch;
    byte *destination = (byte *)bitmap_lock_pixels(g_glyphs_storage.bitmap, wait, &pitch);
    if (destination)
    {
        s_bitmap_element *bitmap = (s_bitmap_element *)g_glyphs_storage.bitmap;
        short_rectangle2d clip;
        clip.left = (short)max(font_render_entry_get(slot)->position.x - 1, 0);
        clip.top = (short)max(font_render_entry_get(slot)->position.y - 1, 0);
        long right = (long)font_render_entry_get(slot)->position.x + header->width + 1;
        clip.right = (short)(right > bitmap->width - 1 ? bitmap->width - 1 : right);
        long bottom = (long)font_render_entry_get(slot)->position.y + header->height + 1;
        clip.bottom = (short)(bottom > bitmap->height - 1 ? bitmap->height - 1 : bottom);
        for (long y = clip.top; y < clip.bottom; y++)
            for (long x = clip.left; x < clip.right; x++)
                *(word *)(destination + y * pitch + x * 2) = 0x0fff;
        long source = 0;
        for (long y = 0; y < header->height; y++)
        {
            word *row = (word *)(destination + (font_render_entry_get(slot)->position.y + y) * pitch + font_render_entry_get(slot)->position.x * 2);
            for (long x = 0; x < header->width; x++) row[x] = pixels[source + x];
            source += header->width;
        }
        bitmap_predict_inline((s_bitmap_predict_view *)g_glyphs_storage.bitmap, 7);
    }
    g_glyphs_storage.cursor.fields.x += header->width + 1;
    g_glyphs_storage.cursor.fields.next = (g_glyphs_storage.cursor.fields.next + 1) & 0x1ff;
}




void font_render_cache_clear();

// Invalidates cached glyph entries and forgets the map's global rendering data.
// @retail 0x226c0
void render_map_end()
{
    font_render_cache_clear();
    g_render_globals_definition = 0;
}



void small_render_targets_dispose();
void placeholder_textures_dispose();
struct s_bitmap_element;
void bitmap_release_texture_and_memory(s_bitmap_element *bitmap);
void texture_cache_dispose();
void geometry_cache_dispose();

// Releases the targets, the transparent queue, the font bitmap, the caches and the device.
// @retail 0x141c0
void render_device_dispose()
{
    if (g_timed_effect_globals)
    {
        memset(g_timed_effect_globals, 0, 0x3fc);
        if (g_render_targets[18].data && !g_render_targets[18].is_pending_release) g_render_targets[18].is_pending_release = 1;
    }
    frame_buffers_release();
    small_render_targets_dispose();
    placeholder_textures_dispose();
    transparent_queue_dispose();
    if (g_glyphs_storage.active)
    {
        font_render_cache_clear();
        bitmap_release_texture_and_memory((s_bitmap_element *)g_glyphs_storage.bitmap);
        g_glyphs_storage.active = 0;
    }
    texture_cache_dispose();
    geometry_cache_dispose();
    if (g_render_device)
    {
        D3DDevice_Release();
        g_render_device = 0;
    }
    if (g_render_device_basic_created) g_render_device_basic_created = 0;
}





extern dword g_render_cull_mode;
dword g_render_reverse_cull_mode;
dword __cdecl pack_color3f(color3f const *color);
void fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction);
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);

// Activates the saved camera and resets the draw states. Mode 1 uses target 18 and other modes use target 0.
// When the frame requests a clear, a changed filter limits it to color.
// @retail 0x132d0
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame)
{
    memcpy(g_frame_storage.data, frame, sizeof(*frame));
    switch (frame->mode)
    {
    case 1:
        g_render_main_target_index = 18;
        break;
    default:
        /* Written this way to match the original's code. */
        do {} while (false);
    case 0:
        g_render_main_target_index = 0;
        break;
    }
    render_state_set_stencil_mode(0);
    g_render_cull_mode = 0x901;
    g_render_reverse_cull_mode = 0x900;
    render_view_set_constants(frame->scaled, frame->view, (real const *)frame->projection, frame->mode);
    if (*(short *)(g_frame_storage.data + 8))
    {
        dword color = 0;
        dword flags = 1;
        if (!g_filter_storage.state.changed)
        {
            flags = 0x61;
            color = pack_color3f((color3f const *)(g_frame_storage.data + 0xc));
        }
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        render_target_clear(flags, color, 1.0f, 0);
    }
    else surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    D3DDevice_SetVertexData4f(15, 0.0f, 0.5f, 1.0f, 42.0f);
    device_state_write_cached(D3DRS_FILLMODE, D3DFILL_SOLID);
    g_render_shader_state_dirty = 1;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    if (((byte const *)frame)[0x26c])
    {
        memcpy(&g_frame_storage.fog_mode, ((byte const *)frame) + 0x14c, 0x120);
        fog_set_shader_constants((byte const *)&g_frame_storage.fog_mode, &g_render_view_storage.camera.position, &g_render_view_storage.camera.forward);
    }
}




extern bool g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled;
extern long g_render_active_mode, g_render_mode_target;
extern void *g_render_active_mode_group;
extern s_record_sources *g_render_active_mode_sources;
void render_state_set_stipple_mode(short mode);
void shadow_map_states_begin();
void shadow_compare_states_begin();

extern bool g_bloom_mask_drawn;

// Returns false for a disabled pass. Otherwise sets up the target and draw states for the mode.
// @retail 0x44370
bool __stdcall render_mode_begin_pass(long mode)
{
    return render_mode_begin(mode);
}







#include "async.h"
#include <float.h>
bool launch_data_check_demo();
void global_preferences_initialize();
void async_queue_start();
void fonts_initialize();
void cache_files_reset_and_open();
void animation_cache_initialize();
void game_state_allocate_storage();
void render_device_initialize();
bool input_open_devices();
void sound_system_initialize();

// Mounts the utility drive and allocates the game state block. Returns false if the launch data check
// fails or the renderer leaves no device. Input and sound start only once a device exists.
// @retail 0x12000
bool program_initialize()
{
    bool result = false;
    XMountSecondaryUtilityDrive();
    g_game_state_block.base = (dword)VirtualAlloc(0, 0x23000, MEM_COMMIT, PAGE_READWRITE);
    g_game_state_block.size = 0;
    if (launch_data_check_demo())
    {
    _control87(0x9001f, 0xfffff);
    async_queue_start();
    global_preferences_initialize();
    fonts_initialize();
    cache_files_reset_and_open();
    animation_cache_initialize();
    game_state_allocate_storage();
    render_device_initialize();
    if (g_render_device)
    {
        input_open_devices();
        sound_system_initialize();
        result = true;
    }
    }
    return result;
}




void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);
extern long g_render_view_stack_top;
struct s_render_camera_viewport;
struct s_view_camera_fields;
bool render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *out);
void view_compute_projection_matrices(s_view_camera_fields const *view, box2f const *clip, byte *out);

// Leaves the current view and makes the saved view below it the current one again.
// @retail 0x13c20
void view_stack_pop()
{
    if (g_render_player_view_count > 1) IDirect3DDevice8_Clear(NULL, 0, 0, 0x80, 0, 1.0f, 0);
    --g_render_view_stack_top;
    if (g_render_view_stack_top >= 0)
    {
        view_stack_activate_frame(&g_saved_frames_storage.frames[g_render_view_stack_top]);
        g_render_view_storage.view_context.player_index = g_saved_frames_storage.frames[g_render_view_stack_top].index;
        memcpy(&g_render_view_storage.view_context.mode, g_saved_frames_storage.frames[g_render_view_stack_top].records, 0x120);
        memcpy(&g_render_view_storage.camera.position, g_saved_frames_storage.frames[g_render_view_stack_top].view, 0x74);
        real bounds[4];
        render_camera_get_clip_bounds((s_render_camera_viewport const *)&g_render_view_storage.camera.position, bounds);
        view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera.position, (box2f const *)bounds, (byte *)&g_render_view_storage.projection.camera);
    }
}





void shader_inputs_mark_view_changed();
bool frame_mode_omits_screen_effects();
bool render_view_is_full_screen();
void __stdcall render_view_passes(long, bool, bool, bool, long, long, real);
void __stdcall render_filter_depth_of_field(real, real, real);
// This pragma and the one after the function keep its calls from being expanded, to match the original's
// code.
#pragma inline_depth(0)

// Draws the scene in one pass unless a full-screen depth blur has a positive split distance and target 18
// is available. The two passes then use separate near and far blur strengths. Mode 2 and views that skip
// screen effects always use one pass.
// @retail 0x13680
void render_view_draw_scene(bool skip_effects)
{
    shader_inputs_mark_view_changed();
    s_timed_effect_globals *effect = timed_effect_update(0);
    if (g_frame_storage.mode == 2)
    {
        render_view_passes(1, 1, false, 0, 0, 0, 0.0f);
        return;
    }
    bool draw_ui = !skip_effects && g_frame_parameters.mode != 6;
    bool world_effects = !skip_effects && g_frame_parameters.mode != 7 && render_view_is_full_screen();
    if (!frame_mode_omits_screen_effects() && !skip_effects && effect && effect->is_depth_blur_active &&
        effect->depth_split_distance > 0.0f && render_view_is_full_screen() && render_target_is_available(18))
    {
        render_view_passes(1, 1, false, world_effects, 1, 1, effect->depth_split_distance);
        g_material_records_storage.positions.state = (s_visible_geometry_pass *)&g_visibility_camera_query;
        render_view_passes(1, 1, false, world_effects, 2, 2, effect->depth_split_distance);
        render_filter_depth_of_field(effect->near_blur_strength, effect->far_blur_strength, effect->depth_split_distance);
    }
    else render_view_passes(1, 1, draw_ui, world_effects, 0, 0, 0.0f);
}
#pragma inline_depth(255)


s_reset_storage g_reset_storage;

s_glyphs_storage g_glyphs_storage;

struct s_bloom_overrides;
extern s_bloom_overrides *g_bloom_overrides;
struct s_shader_external_vectors;
extern s_shader_external_vectors *g_shader_input_context;
void visibility_slot_release(long index);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Resets timed screen effects, bloom settings, cached glyphs and visibility tests for a new map.
// @retail 0x22590
void render_map_begin()
{
    byte *globals = (byte *)g_globals_tag;
    g_render_globals_definition = *(long *)(globals + 0x108) ? *(byte **)(globals + 0x10c) : 0;
    font_render_cache_clear();
    s_timed_effect_globals *effects = g_timed_effect_globals;
    if (effects)
    {
        memset(effects, 0, 0x3fc);
        effects->channel_scales[0] = 1.0f;
        effects->channel_scales[1] = 1.0f;
        effects->channel_scales[2] = 1.0f;
        effects->channel_scales[3] = 1.0f;
        effects->screen_gamma = 1.0f;
    }
    struct s_bloom_fade { real unknown00[2]; real base_strength[2]; real strength_adjustment[2]; };
    struct s_bloom_settings_view { long is_cutscene_active; s_bloom_fade entries[2]; };
    s_bloom_settings_view *s = (s_bloom_settings_view *)g_bloom_settings;
    s->is_cutscene_active = 0;
    for (long i = 0; i < 2; ++i)
    {
        s->entries[i].base_strength[1] = 0.5f;
        s->entries[i].strength_adjustment[1] = 0.5f;
    }
    ((byte *)g_bloom_overrides)[0] = 0;
    ((byte *)g_bloom_overrides)[1] = 0;
    real *value = (real *)(((byte *)g_bloom_overrides) + 4);
    for (long i = 0; i < 5; ++i) value[i] = -1.0f;
    ((byte *)g_bloom_overrides)[0x18] = 1;
    ((byte *)g_bloom_overrides)[0x19] = 0;
    *(real *)(((byte *)g_bloom_overrides) + 0x1c) = -1.0f;
    *(real *)(((byte *)g_bloom_overrides) + 0x20) = -1.0f;
    ((byte *)g_bloom_overrides)[0x1a] = 0;
    memset(&g_render_state_storage, 0, sizeof(g_render_state_storage));
    for (long i = 0; i < 0x1ff; ++i) visibility_slot_release(i);
    if (effects) effects->near_clip_distance = 0.0f;
    // The barrier is there to match the original's code.
    _ReadWriteBarrier();
    g_shader_input_context = 0;
}
#pragma function(_ReadWriteBarrier)

#include "allocator_storage.h"
#include "font_loading_storage.h"
extern bool g_game_state_cache_allocated;
void game_state_cache_files_close();
void sound_system_dispose();
void input_close_all();
void animation_cache_dispose();
void font_cache_pixels_dispose();
void font_cache_dispose();
#if GAME_BUILD
/* The job queue's thread, two locks and semaphore are fields of async_globals (async.h). As separate globals
   they would be second copies that nothing sets. The other build has them to match the original's code. */
#define g_async_worker_handle async_globals.thread
#define g_async_unused_task_lock async_globals.free_list_mutex
#define g_async_queued_task_lock async_globals.work_list_mutex
#define g_async_work_semaphore async_globals.work_semaphore
#else
HANDLE g_async_worker_handle, g_async_unused_task_lock, g_async_queued_task_lock, g_async_work_semaphore;
#endif

// Shuts down sound, rendering and the caches, closes the job thread handles and frees the pool.
// @retail 0x12080
void program_dispose()
{
    if (*(byte *)&g_allocator_storage.state)
    {
        g_game_state_cache_allocated = 0;
        game_state_cache_files_close();
        memset(&g_allocator_storage.state, 0, 0x2540);
    }
    sound_system_dispose();
    input_close_all();
    render_device_dispose();
    animation_cache_dispose();
    font_cache_pixels_dispose();
    font_cache_dispose();
    memset(&g_font_loading_storage.entries, 0, 0x1220);
    CloseHandle(g_async_worker_handle);
    CloseHandle(g_async_work_semaphore);
    CloseHandle(g_async_queued_task_lock);
    CloseHandle(g_async_unused_task_lock);
    if (g_game_state_block.base)
    {
        VirtualFree((void *)g_game_state_block.base, 0, MEM_RELEASE);
        memset(&g_game_state_block, 0, sizeof(g_game_state_block));
    }
}

#include "launch_stack_storage.h"
extern "C" void __stdcall MmFreeContiguousMemory(void *base);
void physical_memory_reserve_game_range();
void main_loop_run_until_exit();

#include "physical_memory_stages.h"

// Shows a blank frame, sets up memory, runs the game between start and shutdown and never returns.
// @retail 0x12190
void program_run()
{
    render_device_show_blank_frame();
    physical_memory_reserve_game_range();
    int depth = g_physical_memory_stages.heap_depth;
    long next = depth + 1;
    g_physical_memory_stages.stage_bottoms[depth + 1] = g_physical_memory_stages.stage_bottoms[depth];
    // Written this way to match the original's code.
    long later = *(long const *)&g_physical_memory_stages.heap_depth;
    g_physical_memory_stages.stage_tops[later + 1] = g_physical_memory_stages.stage_tops[later];
    g_physical_memory_stages.heap_depth = next;
    if (program_initialize())
    {
        main_loop_run_until_exit();
        program_dispose();
    }
    memset(&g_physical_memory_stages.heap_depth, 0, 0x34);
    MmFreeContiguousMemory((void *)0x80061000);
    __assume(0);
}

dword g_vblank_last_swap_count;

// Counts a vertical blank in g_counters_storage.current, on which the main loop waits
// (main_frame_timing.cpp). Returns the blanks since the last swap of the buffers when a new swap has
// happened, else 0. The device calls it outside the main thread, so the counts are volatile.
// @retail 0x14280
long __fastcall render_device_count_vblanks(void const *data)
{
    long result = 0;
    ++*(volatile unsigned __int64 *)&g_counters_storage.current;
    if (((dword const *)data)[1] != g_vblank_last_swap_count)
    {
        result = (long)(*(volatile unsigned __int64 *)&g_counters_storage.current - *(volatile unsigned __int64 *)&g_counters_storage.previous);
        *(unsigned __int64 *)&g_counters_storage.previous = *(volatile unsigned __int64 *)&g_counters_storage.current;
        g_vblank_last_swap_count = ((dword const *)data)[1];
    }
    return result;
}



s_device_setup_storage g_device_setup_storage = {{{0, 0, 1, 0, 3, 0, 0, 0, 1, 0, 0, 0}}};

s_bitmap_element *bitmap_allocate_at_run_time(short width, short height, short levels, short format, word flags);

// Creates the 256 by 256 bitmap that characters are drawn into, and empties its ring of 512 entries.
// @retail 0x1eff0
bool font_render_cache_initialize()
{
    bool result = true;
    byte *bitmap = (byte *)bitmap_allocate_at_run_time(256, 256, 0, 9, 0x810);
    if (bitmap)
    {
        memset(&g_glyphs_storage, 0, sizeof(g_glyphs_storage));
        if (bitmap_create_texture(bitmap))
        {
            g_glyphs_storage.bitmap = (s_bitmap_view *)bitmap;
            g_glyphs_storage.active = true;
            g_glyphs_storage.cursor.fields.x = 1;
            g_glyphs_storage.y = 1;
        }
        else result = false;
    }
    else result = false;
    s_font_render_entry *entry = g_glyphs_storage.entries;
    long count = 512;
    do { memset(entry, 0, sizeof(*entry)); entry->character_index = NONE; ++entry; } while (--count);
    return result;
}


extern long g_font_index_table[11];
struct s_font_character_header;
long font_cache_find_character(long font_index, long character);
struct s_font_cache_flags
{
    dword wait : 1;
    dword create : 1;
};
s_font_character_header *font_cache_get_character_header(long font_index, long character, s_font_cache_flags flags);
void __stdcall font_render_cache_add_character(long character);

// Draws one character, loading it and adding it to the font bitmap first. A shadow color that is not fully
// transparent draws it first in that color, moved right and down by the scale.
// @retail 0x1f490
void __stdcall text_draw_with_shadow(long unused, long font, long character, long color, long shadow,
    real x, real y, real u, real v, real width, real height, real scale, long callback, long context)
{
    real positions[2];
    long index = font_cache_find_character(g_font_index_table[font], character);
    if (index == NONE)
    {
        s_font_cache_flags flags = { true, true };
        font_cache_get_character_header(font, character, flags);
        index = font_cache_find_character(g_font_index_table[font], character);
        if (index == NONE) return;
    }
    font_render_cache_add_character(index);
    if (index == NONE) return;
    long entry = font_cache_character_render_index_get(index);
    if (entry == NONE) return;
    s_font_render_entry *rectangle = font_render_entry_get(entry);
    bool draw_shadow = ((dword)shadow & 0xff000000) > 0;
    do
    {
        positions[0] = x + (draw_shadow ? scale : 0.0f);
        positions[1] = y + (draw_shadow ? scale : 0.0f);
        real const *position_values = (real const *)positions;
        text_draw_glyph_quad((short const *)rectangle, position_values[0], position_values[1], (long)width, (long)height,
            (short)(long)u, (short)(long)v, scale, draw_shadow ? shadow : color,
            (t_1f3a0_callback)callback, (void *)context);
        if (!draw_shadow) break;
        draw_shadow = false;
    } while (true);
}

#include "allocator_storage.h"
#include "crc.h"
void render_globals_set_defaults();
void render_set_screen_bounds(real scale, long y, long x);
void render_memory_initialize();
bool render_targets_initialize();
void timed_effect_initialize();
void geometry_cache_initialize();
void texture_cache_initialize();
void bloom_overrides_allocate();
extern dword g_bitmap_normal_palette_table[256];
extern long g_first_person_fallback_unit_index;
point3f g_4b72b4;

__declspec(noinline) bool palette_create_from_colors(long index, void const *colors, D3DPalette **out);
__declspec(noinline) void render_globals_set_defaults();
__declspec(noinline) void render_set_screen_bounds(real scale, long y, long x);

// Starts the renderer once: the device, the palettes, the default render and texture stage states, the render
// targets, the font bitmap, the caches, the visibility tests and the bloom settings.
// @retail 0x12560
void render_device_initialize()
{
    if (g_render_display_setup.flag) return;
    render_globals_set_defaults();
    short x, y;
    if (g_video_480p_enabled && g_video_progressive_enabled) { y = 0x20; x = 0x18; }
    else { y = 0x30; x = 0x24; }
    render_set_screen_bounds(1.0f, y, x);
    Direct3D_SetPushBufferSize(0x100000, 0x8000);
    bool success;
    if (!render_device_configure(&g_device_setup_storage.settings))
        success = false;
    else
    {
        g_render_shader_state_dirty = 1;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        stipple_patterns_build();
        vertex_shader_cache_initialize();
        success = palette_create_from_colors(3, g_bitmap_normal_palette_table, &g_palette_storage.palette);
        if (success)
            {
                D3DDevice_SetPalette(0, (D3DPalette *)g_palette_storage.palette);
                D3DDevice_SetPalette(1, (D3DPalette *)g_palette_storage.palette);
                D3DDevice_SetPalette(2, (D3DPalette *)g_palette_storage.palette);
                D3DDevice_SetPalette(3, (D3DPalette *)g_palette_storage.palette);
            }
        memset(g_palette_cache_storage.palettes, 0, 0x180);
        if (success)
        {
            D3DDevice_SetShaderConstantMode(D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS);
            D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
            D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
            D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
            D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
            D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
            D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
            D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x204);
            D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
            D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
            D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
            D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0);
            D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
            D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
            D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
            D3DDevice_SetRenderState(D3DRS_SPECULARENABLE, 1);
                        D3DDevice_SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
            D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
            D3DDevice_SetTextureStageState(2, D3DTSS_TEXCOORDINDEX, 2);
            D3DDevice_SetTextureStageState(3, D3DTSS_TEXCOORDINDEX, 3);
        }
    }
    render_memory_initialize();
    if (success && frame_buffers_create() && small_render_targets_create() && render_targets_initialize() && placeholder_textures_create() && transparent_queue_initialize())
    {
        g_render_builtin_vertex_shader_table[0].immediate_vertex_format = 0x24;
        if (font_render_cache_initialize())
        {
            memcpy(&g_4b72b4, g_real_math_origin3d, sizeof(g_4b72b4));
            g_first_person_fallback_unit_index = NONE;
            success = true;
        }
        else success = false;
    }
    else success = false;
    timed_effect_initialize();
    geometry_cache_initialize();
    texture_cache_initialize();
    memset(&g_render_state_storage, 0, sizeof(g_render_state_storage));
    for (long i = 0; i < 0x1ff; ++i) visibility_slot_release(i);
    byte *allocated = g_allocator_storage.state.base_address + g_allocator_storage.state.cpu_allocation_size;
    g_allocator_storage.state.cpu_allocation_size += 0x34;
    long size = 0x34;
    crc32_add_bytes(&g_allocator_storage.state.allocation_size_checksum, &size, 4);
    g_bloom_settings = allocated;
    bloom_overrides_allocate();
    if (success) g_render_display_setup.flag = 1;
}
