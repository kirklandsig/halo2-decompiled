// @flags /O2 /Gr
/* Creates the textures and palettes of the graphics device, and holds the palettes of the current lightmap.
   It also releases the small render targets and fallback textures that src/render_device.cpp creates. */

#include "surface_resource_pairs.h"
#include "palette_cache_storage.h"
#include "palette_storage.h"
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "texture_creation.h"

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword value);
		static dword m_PushSegmentSize;
	};

	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

// The device's code for each bitmap format, in textures of the usual layout (first row) and in linear
// textures (second row). -1 marks a format that is not supported there.
long g_texture_hardware_format_table[2][24] = {
    {0x19, 0, 1, 0x1a, -1, -1, 5, -1, 2, 4, 7, 6,
     -1, -1, 0xc, 0xe, 0xf, 0xb, 0xb, -1, -1, -1, 0x28, 0x28},
    {0x1f, 0x13, 0x1b, 0x20, -1, -1, 0x11, -1, 0x10, 0x1d, 0x1e, 0x12,
     -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0x17, 0x17}
};
// The device's creation flags for each usage index.
dword g_texture_usage_flags_table[12] = { 0, 1, 2, 1, 1, 1, 8, 0x208, 8, 1, 0, 1 };
// The device's codes for palettes of 32, 64, 128 and 256 colors (g_palette_color_count_table).
long g_device_palette_size_table[4] = { 3, 2, 1, 0 };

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

/* The palettes of a lightmap tag. Each group holds the address of palette_count palettes of 256 colors, 0x400
   bytes each. */
struct s_palette_group
{
	byte unknown00[8];
	long palette_count;
	dword palettes;
	byte unknown10[0x58];
};

struct s_palette_tag_data
{
	byte unknown00[0x80];
	long group_count;
	s_palette_group *groups;
};

/* Each structure BSP in the scenario gives the index of its lightmap tag here. */
struct s_palette_source
{
	byte unknown00[0x1c];
	long tag_index;
	byte unknown20[0x24];
};

/* The palette on each texture stage and the one selected last (NONE for the default palette), and the number
   of palettes the lightmap has. */
long g_lightmap_stage_palette_indices[4];
long g_lightmap_active_palette_index = NONE;
long g_lightmap_palette_count;
dword **g_407488;

// Creates an empty flat texture and tells whether it worked. b is the bitmap format, a is 1 for a linear
// texture, and levels is the number of mipmap levels below the full size.
// @retail 0x158f0
bool texture_create_2d(
	short b,
	byte a,
	long width,
	long height,
	long levels,
	long usage_index,
	D3DTexture **out)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(width, height, 1, levels + 1, g_texture_usage_flags_table[usage_index], (D3DFORMAT)g_texture_hardware_format_table[a][b], D3DRTYPE_TEXTURE);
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

// Creates an empty cube texture in the bitmap format b and tells whether it worked.
// @retail 0x159b0
bool texture_build_cubemap(
	long edge,
	short b,
	long levels,
	long usage_index,
	D3DCubeTexture **out)
{
	D3DCubeTexture *texture = (D3DCubeTexture *)D3DDevice_CreateTexture2(edge, edge, 1, levels + 1, g_texture_usage_flags_table[usage_index], (D3DFORMAT)g_texture_hardware_format_table[0][b], D3DRTYPE_CUBETEXTURE);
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

// Creates an empty volume texture in the bitmap format a and tells whether it worked.
// @retail 0x15a60
bool texture_build_volume(
	long usage_index,
	short a,
	long width,
	long height,
	long depth,
	long levels,
	D3DVolumeTexture **out)
{
	D3DVolumeTexture *texture = (D3DVolumeTexture *)D3DDevice_CreateTexture2(width, height, depth, levels + 1, g_texture_usage_flags_table[usage_index], (D3DFORMAT)g_texture_hardware_format_table[0][a], D3DRTYPE_VOLUMETEXTURE);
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

__declspec(noinline) bool device_palette_new(long index, D3DPalette **out);

// Creates an empty palette of 32, 64, 128 or 256 colors (index 0 to 3) and tells whether it worked.
// @retail 0x15b10
bool device_palette_new(
	long index,
	D3DPalette **out)
{
	D3DPalette *result;
	bool created;
	do
	{
		D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)g_device_palette_size_table[index]);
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

extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT);

// Puts the default palette on the four texture stages and prepares the palettes of the loaded structure bsp's
// lightmap, 32 at most. They keep using the colors in the tag.
// @retail 0x15b70
void lightmap_palettes_load(void)
{
	long stage;
	long group_index;
	s_palette_tag_data *field_4_7;

	for (stage = 0; stage < 4; stage++)
	{
		D3DDevice_SetPalette(stage, g_palette_storage.palette);
		g_lightmap_stage_palette_indices[stage] = NONE;
	}

	long tag_index = g_scenario->sources[g_scenario_loaded_structure].tag_index;
	g_lightmap_active_palette_index = NONE;
	g_lightmap_palette_count = 0;
	if (tag_index != NONE)
	{
		field_4_7 = g_tag_instances[tag_index & 0xffff].palette;
		for (group_index = 0; group_index < field_4_7->group_count; group_index++)
		{
			s_palette_group *group = &field_4_7->groups[group_index];
			for (long i = 0; i < group->palette_count; i++)
			{
				if (g_lightmap_palette_count >= 0 && g_lightmap_palette_count < 32)
				{
					XGSetPaletteHeader(D3DPALETTE_256, &g_palette_cache_storage.palettes[g_lightmap_palette_count], (group->palettes + i * 0x400) & 0x7fffffff);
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
	if (index != g_lightmap_active_palette_index && index >= 0 && index < g_lightmap_palette_count && index != g_lightmap_stage_palette_indices[stage])
	{
		D3DDevice_SetPalette(stage, &g_palette_cache_storage.palettes[index]);
		g_lightmap_stage_palette_indices[stage] = index;
		g_lightmap_active_palette_index = index;
	}
}

// Uses the low byte of entry to pick a color. An invalid palette index returns 0xff4060.
// @retail 0x15cd0
dword lightmap_palette_get_color(long index, dword entry)
{
	dword result = 0xff4060;

	if (index >= 0 && index < g_lightmap_palette_count)
	{
		dword *palette = (dword *)(g_palette_cache_storage.palettes[index].Data | 0x80000000);
		if (palette)
		{
			result = palette[entry & 0xff];
		}
	}
	return result;
}

s_palette_storage g_palette_storage;

s_palette_cache_storage g_palette_cache_storage;
