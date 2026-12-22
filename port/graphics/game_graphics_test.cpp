/* port/graphics/game_graphics_test.cpp: the game's own graphics code on
   the headless device. test.py compiles src/unknown_0158f0.cpp (the
   texture, cube, volume and palette creation wrappers, the map's palette
   headers, the palette lookups and the releases) and
   src/unknown_015d00.cpp (the push buffer space the game reserves itself)
   as game objects and links them with this test and the device. The test
   calls them as the game's start-up and frames do (function_14850,
   function_1d0e0, function_1d3f0, function_12560, function_015b70's map
   palettes, function_23ed30's push words) and checks what the game reads
   back. */

#include "test.h"
#include "globals.h"
#include "surface_resource_pairs.h"
#include "palette_storage.h"
#include "palette_cache_storage.h"

extern "C" int __cdecl setenv(const char *name, const char *value, int overwrite);
extern "C" int __cdecl unsetenv(const char *name);
extern "C" int __cdecl remove(const char *path);

/* the palette tag layout, as unknown_0158f0.cpp declares it for itself */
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

struct s_palette_source
{
	byte unknown00[0x1c];
	long tag_index;
	byte unknown20[0x24];
};

/* the game's functions under test (unknown_0158f0.cpp, unknown_015d00.cpp) */
bool function_0158f0(short b, byte a, long width, long height, long levels, long usage_index, D3DTexture **out);
bool function_0159b0(long edge, short b, long levels, long usage_index, D3DCubeTexture **out);
bool function_015a60(long usage_index, short a, long width, long height, long depth, long levels, D3DVolumeTexture **out);
bool function_015b10(long index, D3DPalette **out);
void function_015b70(void);
void function_015c90(long stage, long index);
dword function_015cd0(long index, dword entry);
void function_014a60(void);
void function_01d2a0(void);
bool function_015d00(dword **out, long count);
extern D3DResource *g_485ae4;
extern D3DResource *g_485ae8;
extern D3DResource *g_485aec;
extern long g_5093ac;
extern long g_484dc0[4];

/* the three globals unknown_0158f0.cpp reads that other files define: the
   map's palette source (g_4e0350->sources[g_4686c4].tag_index) and the
   tag instances (g_4e3b44[tag & 0xffff].palette) */
short g_4686c4;
s_palette_source_globals *g_4e0350;
s_tag_instance *g_4e3b44;

static unsigned int video_used(void)
{
	unsigned int used = 0, free_bytes = 0;
	port_video_usage(&used, &free_bytes);
	return used;
}

int main()
{
	void *device = NULL;
	{
		/* function_12490's block */
		D3DPRESENT_PARAMETERS parameters;
		unsigned char *bytes = (unsigned char *)&parameters;
		for (unsigned i = 0; i < sizeof(parameters); i++)
			bytes[i] = 0;
		parameters.BackBufferWidth = 640;
		parameters.BackBufferHeight = 480;
		parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
		parameters.EnableAutoDepthStencil = true;
		parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
		parameters.FullScreen_RefreshRateInHz = 60;
		Direct3D_SetPushBufferSize(0x100000, 0x8000);
		Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
			(D3DDevice **)&device);
	}
	unsigned int start = video_used();

	/* ---- function_12560 and function_1d3f0: the start-up palette ---- */
	{
		D3DPalette *palette = NULL;
		bool created = function_015b10(3, &palette);
		TEST_CHECK("function_015b10", "index 3 gives a palette (D3DDevice_CreatePalette2)", created && palette != NULL);
		D3DCOLOR *destination = D3DPalette_Lock2(palette, 0);
		bool filled = destination != NULL;
		for (int i = 0; filled && i < 256; i++)
			destination[i] = 0xff000000 | i;
		D3DPalette_Unlock(palette);
		TEST_CHECK("function_015b10", "its 256 colours (g_43e8e8[3]) take function_1d3f0's copy", filled);
		g_484dbc = palette;
		for (int stage = 0; stage < 4; stage++)
			D3DDevice_SetPalette(stage, g_484dbc);
		D3DPalette *small = NULL;
		TEST_CHECK("function_015b10", "index 0 gives the 32-colour palette",
			function_015b10(0, &small) && small != NULL);
		D3DResource_Release(small);
	}

	/* ---- function_14850: the two 64 x 64 render textures and their surfaces ---- */
	{
		bool first = function_0158f0(11, 0, 64, 64, 0, 1, &g_surface_resource_pairs.pairs[0].texture);
		g_509378 = D3DTexture_GetSurfaceLevel2(g_509374, 0);
		bool second = function_0158f0(11, 0, 64, 64, 0, 1, &g_surface_resource_pairs.pairs[1].texture);
		g_509380 = D3DTexture_GetSurfaceLevel2(g_50937c, 0);
		TEST_CHECK("function_0158f0", "two 64 x 64 textures (format 11 of row 0)", first && second && g_509374 && g_50937c);
		TEST_CHECK("function_0158f0", "level 0 surfaces over them", g_509378 && g_509380 && g_509378->Data == g_509374->Data);
		D3DSURFACE_DESC description;
		D3DSurface_GetDesc(g_509378, &description);
		TEST_CHECK("function_0158f0", "the surface reads 64 x 64 of g_450768[0][11]",
			description.Width == 64 && description.Height == 64 && description.Format == 6);
		D3DTexture *linear = NULL;
		TEST_CHECK("function_0158f0", "a row 1 (linear) format: 0x12 for bitmap format 11",
			function_0158f0(11, 1, 640, 480, 0, 1, &linear) && linear && ((linear->Format >> 8) & 0xff) == 0x12 &&
			linear->Size == 0x271df27f);
		D3DResource_Release(linear);
	}

	/* ---- function_1d0e0: the 4 x 4 texture, volume and cube, filled ---- */
	{
		bool result = function_0158f0(9, 0, 4, 4, 0, 0, (D3DTexture **)&g_485ae4) &&
			function_015a60(0, 9, 4, 4, 4, 0, (D3DVolumeTexture **)&g_485ae8) &&
			function_0159b0(4, 9, 0, 0, (D3DCubeTexture **)&g_485aec);
		TEST_CHECK("function_015a60", "function_1d0e0's 4 x 4 x 4 volume", result && g_485ae8 != NULL);
		TEST_CHECK("function_0159b0", "function_1d0e0's 4 x 4 cube", result && g_485aec != NULL);
		word colors[2] = { 0x0f00, 0xf0f0 };
		D3DLOCKED_RECT rectangle;
		D3DTexture_LockRect((D3DTexture *)g_485ae4, 0, &rectangle, NULL, 0);
		word *out = (word *)rectangle.pBits;
		for (long i = 0; i < 16; i++)
			out[i] = colors[i & 1];
		D3DTexture_UnlockRect((D3DTexture *)g_485ae4, 0);
		D3DLOCKED_BOX box;
		D3DVolumeTexture_LockBox((D3DVolumeTexture *)g_485ae8, 0, &box, NULL, 0);
		out = (word *)box.pBits;
		for (long j = 0; j < 64; j++)
			out[j] = colors[j & 1];
		D3DVolumeTexture_UnlockBox((D3DVolumeTexture *)g_485ae8, 0);
		bool faces = true;
		for (long face = 0; face < 6; face++)
		{
			D3DCubeTexture_LockRect((D3DCubeTexture *)g_485aec, (D3DCUBEMAP_FACES)face, 0, &rectangle, NULL, 0);
			out = (word *)rectangle.pBits;
			faces = faces && out != NULL && rectangle.Pitch == 8;
			for (long k = 0; out && k < 16; k++)
				out[k] = colors[k & 1];
			D3DCubeTexture_UnlockRect((D3DCubeTexture *)g_485aec, (D3DCUBEMAP_FACES)face, 0);
		}
		TEST_CHECK("function_0159b0", "six faces of 16 two-byte texels (function_1d0e0's fill)", faces);
		TEST_CHECK("function_0158f0", "the 4 x 4 texture's 16 texels kept",
			((word *)(((D3DTexture *)g_485ae4)->Data | 0x80000000))[15] == 0xf0f0);
	}

	/* ---- function_015b70: the map's palettes, then function_015c90 and function_015cd0 ---- */
	{
		/* three 256-colour palettes in the device's memory (the game's tag
		   data lives in its physical memory and is read at | 0x80000000) */
		D3DTexture *store = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, 6, D3DRTYPE_TEXTURE);
		dword base = store->Data | 0x80000000;
		for (int i = 0; i < 3 * 256; i++)
			((dword *)base)[i] = 0x10000 * (i / 256) + (i % 256);
		static s_palette_group group;
		static s_palette_tag_data tag;
		static s_palette_source sources[2];
		static s_palette_source_globals globals;
		static s_tag_instance instances[8];
		group.palette_count = 3;
		group.palettes = base;
		tag.group_count = 1;
		tag.groups = &group;
		sources[1].tag_index = 0x10005;
		globals.sources = sources;
		instances[5].palette = &tag;
		g_4686c4 = 1;
		g_4e0350 = &globals;
		g_4e3b44 = instances;
		function_015b70();
		TEST_CHECK("function_015b70", "three palette headers (XGSetPaletteHeader)", g_5093ac == 3 && g_484dd0[2].Common == 0x30001);
		TEST_CHECK("function_015cd0", "palette 1, entry 5, read at data | 0x80000000", function_015cd0(1, 5) == 0x10005);
		TEST_CHECK("function_015cd0", "palette 2, entry 255", function_015cd0(2, 0x1ff) == 0x200ff);
		function_015c90(2, 1);
		TEST_CHECK("function_015c90", "sets palette 1 on stage 2 (D3DDevice_SetPalette)", g_484dc0[2] == 1);
		D3DResource_Release(store);
	}

	/* ---- function_015d00: push buffer space, as function_23ed30 asks for it ---- */
	{
		dword *push = NULL;
		bool ok = function_015d00(&push, 0x2e);
		TEST_CHECK("function_015d00", "0x2e words at the push pointer", ok && push != NULL && test_writable(push, 0x2f * 4, 1));
		DWORD *words = (DWORD *)D3D__pDevice;
		D3DDevice_EndPush((DWORD *)push + 0x2e);
		/* at the limit, the game asks the device for the space itself */
		words[0] = words[1] + 0x40 * 4;
		ok = function_015d00(&push, 0x7ff);
		TEST_CHECK("function_015d00", "0x7ff words past the limit come from D3D::MakeRequestedSpace",
			ok && push != NULL && (DWORD)push < words[1] && test_writable(push, 0x800 * 4, 2));
		D3DDevice_EndPush((DWORD *)push + 0x7ff);
		ok = function_015d00(&push, 0x800);
		TEST_CHECK("function_015d00", "0x800 words is refused (null)", !ok && push == NULL);
		bool always = true;
		for (int i = 0; i < 5000 && always; i++)
		{
			ok = function_015d00(&push, 0x2e);
			always = ok && push != NULL;
			if (always)
			{
				push[0] = i;
				push[0x2e] = i;
				D3DDevice_EndPush((DWORD *)push + 0x2e);
			}
		}
		TEST_CHECK("function_015d00", "5000 reservations of 0x2e words", always);
	}

	/* ---- function_014a60 and function_01d2a0: the releases ---- */
	{
		function_014a60();
		function_01d2a0();
		TEST_CHECK("function_014a60", "surfaces and textures released, the globals cleared",
			!g_509374 && !g_509378 && !g_50937c && !g_509380);
		TEST_CHECK("function_01d2a0", "the 4 x 4 resources released", !g_485ae4 && !g_485ae8 && !g_485aec);
		/* round 348 (lane 7): stages 0, 1 and 3 still have the palette
		   function_12560 sets on all four: its last release leaves it
		   there, and it goes when no stage has it any more */
		D3DResource_Release(g_484dbc);
		unsigned int held = video_used();
		for (DWORD stage = 0; stage < 4; stage++)
		{
			D3DDevice_SetTexture(stage, NULL);
			D3DDevice_SetPalette(stage, NULL);
		}
		unsigned int end = video_used();
		TEST_CHECK("function_014a60", "a palette released while stages have it stays until they get another", held > end);
		if (end != start)
			printf("video memory in use: %u at the start, %u at the end\n", start, end);
		TEST_CHECK("function_014a60", "the device's memory is back where it started", end == start);
	}

	D3DDevice_Release();

	/* ---- function_015d00 with the push recorder on (graphics_record.c):
	   the game's own space check asks the device every time, so the
	   words that follow are counted under the game function that asked ---- */
	{
		D3DPRESENT_PARAMETERS parameters;
		unsigned char *bytes = (unsigned char *)&parameters;
		for (unsigned i = 0; i < sizeof(parameters); i++)
			bytes[i] = 0;
		parameters.BackBufferWidth = 640;
		parameters.BackBufferHeight = 480;
		parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
		parameters.FullScreen_RefreshRateInHz = 60;
		parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
		setenv("HALO2_PORT_PUSH_RECORD", "build/port/graphics/game_record_test.tsv", 1);
		Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
			(D3DDevice **)&device);
		DWORD *words = (DWORD *)D3D__pDevice;
		bool asked = words != NULL;
		for (int i = 0; i < 3 && asked; i++)
		{
			dword *push = NULL;
			bool ok = function_015d00(&push, 0x2e);
			/* the recorder hands out the buffer's start + 0x80 words each
			   time; without asking, the pointer would be past the last
			   words written */
			asked = ok && push != NULL && (DWORD)push == words[0] && (DWORD)push == words[1] + 0x80 * 4;
			if (asked)
			{
				push[0] = D3DPUSH_ENCODE(0x1a00, 4);
				D3DDevice_EndPush((DWORD *)push + 5);
			}
		}
		D3DDevice_Swap(0);
		D3DDevice_Release();
		unsetenv("HALO2_PORT_PUSH_RECORD");
		remove("build/port/graphics/game_record_test.tsv");
		TEST_CHECK("function_015d00", "with the push recorder on, it asks the device every time (3 of 3)", asked);
	}

	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
