// @flags /O2 /Gr
/* Creates the textures and palettes of the graphics device, and holds the palettes of the current lightmap
   (the light on the level's surfaces, worked out in advance and stored as pictures). Start with texture_create_2d
   for a texture and with lightmap_palettes_load for the colors of the lightmap.
   It also releases the small render targets and fallback textures that src/render_device.cpp creates. */

#include "surface_resource_pairs.h"
#include "lightmap_device_palettes.h"
#include "default_palette.h"
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "texture_creation.h"
#include "bitmap_layout.h"
#include "lightmap_object_lookup.h"
#include "map_tags_and_load_progress.h"

// The device uses separate codes for linear and swizzled images. The two
// palette formats share a code, as do the two formats with two color channels.
enum
{
	k_device_format_alpha_8 = 0x19,
	k_device_format_gray_8 = 0,
	k_device_format_alpha_gray_8 = 1,
	k_device_format_alpha_8_gray_8 = 0x1a,
	k_device_format_red_5_green_6_blue_5 = 5,
	k_device_format_alpha_1_color_5 = 2,
	k_device_format_alpha_4_color_4 = 4,
	k_device_format_color_no_alpha = 7,
	k_device_format_dxt1 = 0xc,
	k_device_format_dxt3 = 0xe,
	k_device_format_dxt5 = 0xf,
	k_device_format_palette = 0xb,
	k_device_format_two_channels = 0x28,

	k_device_format_alpha_8_linear = 0x1f,
	k_device_format_gray_8_linear = 0x13,
	k_device_format_alpha_gray_8_linear = 0x1b,
	k_device_format_alpha_8_gray_8_linear = 0x20,
	k_device_format_red_5_green_6_blue_5_linear = 0x11,
	k_device_format_alpha_1_color_5_linear = 0x10,
	k_device_format_alpha_4_color_4_linear = 0x1d,
	k_device_format_color_no_alpha_linear = 0x1e,
	k_device_format_two_channels_linear = 0x17
};

// Columns follow e_bitmap_format. NONE marks an unsupported format.
long g_texture_hardware_format_table[k_texture_layout_count][k_bitmap_format_count] =
{
	{
		k_device_format_alpha_8, k_device_format_gray_8,
		k_device_format_alpha_gray_8, k_device_format_alpha_8_gray_8,
		NONE, NONE, k_device_format_red_5_green_6_blue_5, NONE,
		k_device_format_alpha_1_color_5, k_device_format_alpha_4_color_4,
		k_device_format_color_no_alpha, k_device_format_color,
		NONE, NONE, k_device_format_dxt1, k_device_format_dxt3, k_device_format_dxt5,
		k_device_format_palette, k_device_format_palette, NONE, NONE, NONE,
		k_device_format_two_channels, k_device_format_two_channels
	},
	{
		k_device_format_alpha_8_linear, k_device_format_gray_8_linear,
		k_device_format_alpha_gray_8_linear, k_device_format_alpha_8_gray_8_linear,
		NONE, NONE, k_device_format_red_5_green_6_blue_5_linear, NONE,
		k_device_format_alpha_1_color_5_linear, k_device_format_alpha_4_color_4_linear,
		k_device_format_color_no_alpha_linear, k_device_format_color_linear,
		NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE,
		k_device_format_two_channels_linear, k_device_format_two_channels_linear
	}
};

enum
{
	k_texture_usage_count = 12,
	k_device_texture_plain = 0,
	k_device_texture_render_target = 1,
	k_device_texture_usage_flag_1 = 2,
	k_device_texture_usage_flag_3 = 8,
	k_device_texture_usage_flag_9 = 0x200,
	k_texture_single_slice = 1,
	k_device_palette_size_count = 4,
	k_device_palette_32 = 3,
	k_device_palette_64 = 2,
	k_device_palette_128 = 1,
	k_device_palette_256 = 0,
	k_palette_device_address_mask = 0x7fffffff,
	k_palette_entry_mask = 0xff,
	k_missing_palette_color = 0xff4060
};

#define k_palette_cpu_address_bit 0x80000000

// Maps each texture use to the flags passed to the graphics device. Only the first two indices have
// callers. The numbers in usage_flag_1, usage_flag_3 and usage_flag_9 are bit positions.
// The purpose of those three bits is unknown.
dword g_texture_usage_flags_table[k_texture_usage_count] =
{
	k_device_texture_plain, k_device_texture_render_target, k_device_texture_usage_flag_1,
	k_device_texture_render_target, k_device_texture_render_target, k_device_texture_render_target,
	k_device_texture_usage_flag_3, k_device_texture_usage_flag_3 | k_device_texture_usage_flag_9,
	k_device_texture_usage_flag_3, k_device_texture_render_target,
	k_device_texture_plain, k_device_texture_render_target
};

// g_palette_color_count_table lists these in increasing order of color count.
long g_device_palette_size_table[k_device_palette_size_count] =
{
	k_device_palette_32, k_device_palette_64, k_device_palette_128, k_device_palette_256
};

s_surface_resource_pairs g_surface_resource_pairs;
D3DResource *g_placeholder_flat_texture;
D3DResource *g_placeholder_volume_texture;
D3DResource *g_placeholder_cube_texture;

// Releases the two 64 by 64 render target textures and their surfaces.
// @retail 0x14a60
void small_render_targets_dispose(void)
{
	if (g_surface_resource_pairs.pairs[0].surface)
	{
		D3DResource_Release(g_surface_resource_pairs.pairs[0].surface);
		g_surface_resource_pairs.pairs[0].surface = NULL;
	}
	if (g_surface_resource_pairs.pairs[1].surface)
	{
		D3DResource_Release(g_surface_resource_pairs.pairs[1].surface);
		g_surface_resource_pairs.pairs[1].surface = NULL;
	}
	if (g_surface_resource_pairs.pairs[0].texture)
	{
		D3DResource_Release(g_surface_resource_pairs.pairs[0].texture);
		g_surface_resource_pairs.pairs[0].texture = NULL;
	}
	if (g_surface_resource_pairs.pairs[1].texture)
	{
		D3DResource_Release(g_surface_resource_pairs.pairs[1].texture);
		g_surface_resource_pairs.pairs[1].texture = NULL;
	}
}

// Releases the flat, volume and cube textures that stand in for a bitmap that is not loaded.
// @retail 0x1d2a0
void placeholder_textures_dispose(void)
{
	if (g_placeholder_flat_texture)
	{
		D3DResource_Release(g_placeholder_flat_texture);
		g_placeholder_flat_texture = NULL;
	}
	if (g_placeholder_volume_texture)
	{
		D3DResource_Release(g_placeholder_volume_texture);
		g_placeholder_volume_texture = NULL;
	}
	if (g_placeholder_cube_texture)
	{
		D3DResource_Release(g_placeholder_cube_texture);
		g_placeholder_cube_texture = NULL;
	}
}

/* The palette on each texture stage and the one selected last (NONE for the default palette), and the number
   of lightmap palettes loaded. */
long g_lightmap_stage_palette_indices[k_texture_stage_count];
long g_lightmap_active_palette_index = NONE;
long g_lightmap_palette_count;
dword **g_407488; // No game code reads or writes this pointer.

// Creates an empty flat texture in the requested format and tells whether it worked.
// For all three texture shapes, levels counts the mipmaps below full size. The device counts full size too.
// @retail 0x158f0
bool texture_create_2d(
	short format,
	byte is_linear,
	long width,
	long height,
	long levels,
	long usage_index,
	D3DTexture **out)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(
		width, height, k_texture_single_slice, levels + 1,
		g_texture_usage_flags_table[usage_index],
		(D3DFORMAT)g_texture_hardware_format_table[is_linear][format], D3DRTYPE_TEXTURE);
	D3DTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

// Creates an empty cube texture in the requested format and tells whether it worked.
// @retail 0x159b0
bool texture_build_cubemap(
	long edge,
	short format,
	long levels,
	long usage_index,
	D3DCubeTexture **out)
{
	D3DCubeTexture *texture = (D3DCubeTexture *)D3DDevice_CreateTexture2(
		edge, edge, k_texture_single_slice, levels + 1,
		g_texture_usage_flags_table[usage_index],
		(D3DFORMAT)g_texture_hardware_format_table[_texture_layout_swizzled][format], D3DRTYPE_CUBETEXTURE);
	D3DCubeTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

// Creates an empty volume texture in the requested format and tells whether it worked.
// @retail 0x15a60
bool texture_build_volume(
	long usage_index,
	short format,
	long width,
	long height,
	long depth,
	long levels,
	D3DVolumeTexture **out)
{
	D3DVolumeTexture *texture = (D3DVolumeTexture *)D3DDevice_CreateTexture2(
		width, height, depth, levels + 1,
		g_texture_usage_flags_table[usage_index],
		(D3DFORMAT)g_texture_hardware_format_table[_texture_layout_swizzled][format], D3DRTYPE_VOLUMETEXTURE);
	D3DVolumeTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

// Creates an empty device palette and returns true on success.
// Keep palette allocation out of line in the original build.
__declspec(noinline) bool device_palette_new(long size_index, D3DPalette **out);

// Creates an empty palette of 32, 64, 128 or 256 colors (index 0 to 3) and tells whether it worked.
// @retail 0x15b10
bool device_palette_new(
	long size_index,
	D3DPalette **out)
{
	D3DPalette *result;
	bool created;
	do
	{
		D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)g_device_palette_size_table[size_index]);
		if (!palette)
		{
			result = NULL;
			created = false;
			break;
		}
		result = palette;
		created = true;
	} while (false);
	*out = result;
	return created;
}

/* The graphics library's function that describes colors already in memory as a palette of the device. */
extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT);

// Puts the default palette on the four texture stages and prepares the palettes of the lightmap that belongs to
// the loaded structure BSP (the section of the level in memory), 32 at most. They keep using the colors in the tag.
// @retail 0x15b70
void lightmap_palettes_load(void)
{
	long stage;
	long group_index;
	s_lightmap_tag_view *lightmap_tag;

	for (stage = 0; stage < k_texture_stage_count; stage++)
	{
		D3DDevice_SetPalette(stage, g_default_palette.palette);
		g_lightmap_stage_palette_indices[stage] = NONE;
	}

	long tag_index = g_scenario->structure_references[g_scenario_loaded_structure].lightmap_tag_index;
	g_lightmap_active_palette_index = NONE;
	g_lightmap_palette_count = 0;
	if (tag_index != NONE)
	{
		lightmap_tag = (s_lightmap_tag_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		for (group_index = 0; group_index < lightmap_tag->count; group_index++)
		{
			s_level_lightmap *group = &lightmap_tag->lighting[group_index];
			for (long i = 0; i < group->palette_count; i++)
			{
				if (g_lightmap_palette_count >= 0 && g_lightmap_palette_count < k_lightmap_palette_limit)
				{
					/* lightmap_palette_get_color puts the high address bit back to read the colors. */
					XGSetPaletteHeader(D3DPALETTE_256,
						&g_lightmap_device_palettes.palettes[g_lightmap_palette_count],
						(group->palettes + i * k_lightmap_palette_size) & k_palette_device_address_mask);
					g_lightmap_palette_count++;
				}
			}
		}
	}
}

// Puts one of the lightmap palettes on a texture stage. The palette selected last is remembered for all
// stages together, so selecting it for a second stage right after the first does nothing.
// @retail 0x15c90
void lightmap_palette_select(long stage, long index)
{
	if (index != g_lightmap_active_palette_index && index >= 0 && index < g_lightmap_palette_count &&
		index != g_lightmap_stage_palette_indices[stage])
	{
		D3DDevice_SetPalette(stage, &g_lightmap_device_palettes.palettes[index]);
		g_lightmap_stage_palette_indices[stage] = index;
		g_lightmap_active_palette_index = index;
	}
}

// Returns a color of a lightmap palette, picked by the low byte of entry. Without such a palette the color is a
// bright red.
// @retail 0x15cd0
dword lightmap_palette_get_color(long index, dword entry)
{
	dword result = k_missing_palette_color;

	if (index >= 0 && index < g_lightmap_palette_count)
	{
		dword *palette = (dword *)(g_lightmap_device_palettes.palettes[index].Data | k_palette_cpu_address_bit);
		// The high address bit makes this check redundant in the original build.
		if (palette)
		{
			result = palette[entry & k_palette_entry_mask];
		}
	}
	return result;
}

s_default_palette g_default_palette;

s_lightmap_device_palettes g_lightmap_device_palettes;
