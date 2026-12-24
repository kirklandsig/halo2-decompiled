#include "surface_resource_pairs.h"
// @flags /O2 /Gr
#include "palette_cache_storage.h"
#include "palette_storage.h"
/* TEXTURE_CREATION.CPP: D3D texture and palette creation (the D3D header
   allocation is inlined from the SDK's D3DDevice_CreateTexture2) */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword value);
		static dword m_PushSegmentSize;
	};

	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

// Retail has two 24-entry format rows; unrelated data starts at 0x450828.
// Values map bitmap formats to hardware formats, with -1 for unsupported ones.
long g_450768[2][24] = {
    {0x19, 0, 1, 0x1a, -1, -1, 5, -1, 2, 4, 7, 6,
     -1, -1, 0xc, 0xe, 0xf, 0xb, 0xb, -1, -1, -1, 0x28, 0x28},
    {0x1f, 0x13, 0x1b, 0x20, -1, -1, 0x11, -1, 0x10, 0x1d, 0x1e, 0x12,
     -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0x17, 0x17}
};
dword g_43e8a8[12] = { 0, 1, 2, 1, 1, 1, 8, 0x208, 8, 1, 0, 1 };
long g_43e8d8[4] = { 3, 2, 1, 0 };  // verified at 0x43e8d8; g_43e8e8 follows it

s_surface_resource_pairs g_surface_resource_pairs;
D3DResource *g_485ae4;
D3DResource *g_485ae8;
D3DResource *g_485aec;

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

// Releases the small checkered 2d, volume and cube textures.
// @retail 0x1d2a0
void placeholder_textures_dispose(void)
{
	if (g_485ae4)
	{
		D3DResource_Release(g_485ae4);
		g_485ae4 = NULL;
	}
	if (g_485ae8)
	{
		D3DResource_Release(g_485ae8);
		g_485ae8 = NULL;
	}
	if (g_485aec)
	{
		D3DResource_Release(g_485aec);
		g_485aec = NULL;
	}
}

/* the palette tag data: a list of palette groups, each pointing at 256-color
   palettes (0x400 bytes apart) that are loaded into D3D palette headers */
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

/* one entry of the global array at +0x214; the palette tag index is at +0x1c */
struct s_palette_source
{
	byte unknown00[0x1c];
	long tag_index;
	byte unknown20[0x24];
};


long g_484dc0[4];
long g_467000 = NONE;
long g_5093ac;
dword **g_407488;


// Creates a 2d texture from a bitmap format, tiled or linear, and tells whether it worked.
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
	D3DTexture *texture = D3DDevice_CreateTexture2(width, height, 1, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[a][b], D3DRTYPE_TEXTURE);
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

// Creates a cube texture from a bitmap format and tells whether it worked.
// @retail 0x159b0
bool texture_build_cubemap(
	long edge,
	short b,
	long levels,
	long usage_index,
	D3DCubeTexture **out)
{
	D3DCubeTexture *texture = (D3DCubeTexture *)D3DDevice_CreateTexture2(edge, edge, 1, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[0][b], D3DRTYPE_CUBETEXTURE);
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

// Creates a volume texture from a bitmap format and tells whether it worked.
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
	D3DVolumeTexture *texture = (D3DVolumeTexture *)D3DDevice_CreateTexture2(width, height, depth, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[0][a], D3DRTYPE_VOLUMETEXTURE);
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

// Creates an empty device palette of one of four sizes and tells whether it worked.
// @retail 0x15b10
bool device_palette_new(
	long index,
	D3DPalette **out)
{
	D3DPalette *result;
	bool created;
	do
	{
		D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)g_43e8d8[index]);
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

// Clears the four palette stages and builds a header for each palette of the current lightmap, 32 at most.
// @retail 0x15b70
void lightmap_palettes_load(void)
{
	long stage;
	long group_index;
	s_palette_tag_data *field_4_7;

	for (stage = 0; stage < 4; stage++)
	{
		D3DDevice_SetPalette(stage, g_palette_storage.palette);
		g_484dc0[stage] = NONE;
	}

	long tag_index = g_4e0350->sources[g_4686c4].tag_index;
	g_467000 = NONE;
	g_5093ac = 0;
	if (tag_index != NONE)
	{
		field_4_7 = g_4e3b44[tag_index & 0xffff].palette;
		for (group_index = 0; group_index < field_4_7->group_count; group_index++)
		{
			s_palette_group *group = &field_4_7->groups[group_index];
			for (long i = 0; i < group->palette_count; i++)
			{
				if (g_5093ac >= 0 && g_5093ac < 32)
				{
					XGSetPaletteHeader(D3DPALETTE_256, &g_palette_cache_storage.palettes[g_5093ac], (group->palettes + i * 0x400) & 0x7fffffff);
					g_5093ac++;
				}
			}
		}
	}
}

// Sets a texture stage to one of the lightmap palettes unless it has it already.
// @retail 0x15c90
void lightmap_palette_select(long stage, long index)
{
	if (index != g_467000 && index >= 0 && index < g_5093ac && index != g_484dc0[stage])
	{
		D3DDevice_SetPalette(stage, &g_palette_cache_storage.palettes[index]);
		g_484dc0[stage] = index;
		g_467000 = index;
	}
}

// Returns the color of an entry in a lightmap palette, or a fixed color when there is no such palette.
// @retail 0x15cd0
dword lightmap_palette_get_color(long index, dword entry)
{
	dword result = 0xff4060;

	if (index >= 0 && index < g_5093ac)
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
