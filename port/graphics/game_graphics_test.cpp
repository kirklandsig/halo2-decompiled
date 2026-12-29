/* port/graphics/game_graphics_test.cpp tests the game's graphics functions on the headless device.
   Start at main. It creates the device twice. With the first device it checks textures, palettes,
   push buffer reservations and releases. It creates the second with the push recorder on and checks
   that each reservation goes through the device.

   test.py compiles src/rendering/texture_creation.cpp and src/rendering/push_buffer_reserve.cpp as game objects
   and links them with this test and the device. The first supplies the texture, cube, volume
   and palette creation functions, the map's palette headers, palette lookups and releases.
   The second reserves push buffer space for the game.

   The test follows the calls in small_render_targets_create, placeholder_textures_create,
   palette_create_from_colors and render_device_initialize. It also checks the map palettes
   that lightmap_palettes_load sets up and the space that effect_sprite_draw_quad requests. */

#include "test.h"
#include "globals.h"
#include "device_push_words.h"
#include "texture_creation.h"
#include "bitmap_layout.h"
#include "surface_resource_pairs.h"
#include "default_palette.h"
#include "lightmap_device_palettes.h"
#include "lightmap_object_lookup.h"
#include "map_tags_and_load_progress.h"

/* Game calls without a declaration in texture_creation.h. */
bool texture_build_cubemap(long edge, short bitmap_format, long levels, long usage_index, D3DCubeTexture **out);
bool texture_build_volume(long usage_index, short bitmap_format, long width, long height, long depth, long levels,
	D3DVolumeTexture **out);
bool device_palette_new(long index, D3DPalette **out);
bool push_buffer_reserve(dword **out, long count);
extern D3DResource *g_placeholder_flat_texture;
extern D3DResource *g_placeholder_volume_texture;
extern D3DResource *g_placeholder_cube_texture;
extern long g_lightmap_palette_count;

/* the three globals texture_creation.cpp reads that other files define: the
   map's lightmap (g_scenario->structure_references[g_scenario_loaded_structure].lightmap_tag_index) and the
   tag instances */
short g_scenario_loaded_structure;
s_loaded_scenario *g_scenario;
s_tag_instance *g_tag_instances;

static unsigned int video_used(void)
{
	unsigned int used = 0, free_bytes = 0;
	port_video_usage(&used, &free_bytes);
	return used;
}

/* Returns the settings that both devices share: the size and color format of
   render_device_create_basic and a fixed refresh rate of 60 Hz. */
static D3DPRESENT_PARAMETERS basic_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.BackBufferWidth = 640;
	parameters.BackBufferHeight = 480;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.FullScreen_RefreshRateInHz = 60;
	return parameters;
}

static void create_device(void)
{
	void *device = NULL;
	D3DPRESENT_PARAMETERS parameters = basic_parameters();
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	enum { PUSH_BUFFER_BYTES = 0x100000, PUSH_SEGMENT_BYTES = 0x8000 };
	Direct3D_SetPushBufferSize(PUSH_BUFFER_BYTES, PUSH_SEGMENT_BYTES);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
}

/* render_device_initialize and palette_create_from_colors: the start-up palette */
static void start_up_palette(void)
{
	D3DPalette *palette = NULL;
	bool created = device_palette_new(3, &palette);
	TEST_CHECK("device_palette_new", "index 3 gives a palette (D3DDevice_CreatePalette2)", created && palette != NULL);
	D3DCOLOR *destination = D3DPalette_Lock2(palette, 0);
	bool filled = destination != NULL;
	for (int i = 0; filled && i < 256; i++)
		destination[i] = 0xff000000 | i;
	D3DPalette_Unlock(palette);
	TEST_CHECK("device_palette_new", "its 256 colours (g_palette_color_count_table[3]) take palette_create_from_colors's copy", filled);
	g_default_palette.palette = palette;
	for (int stage = 0; stage < k_texture_stage_count; stage++)
		D3DDevice_SetPalette(stage, g_default_palette.palette);
	D3DPalette *small = NULL;
	TEST_CHECK("device_palette_new", "index 0 gives the 32-colour palette",
		device_palette_new(0, &small) && small != NULL);
	D3DResource_Release(small);
}

/* small_render_targets_create: the two 64 x 64 render textures and their surfaces */
static void small_render_targets(void)
{
	s_surface_resource_pair *pairs = g_surface_resource_pairs.pairs;
	bool created[k_small_render_target_count];
	for (int i = 0; i < k_small_render_target_count; i++)
	{
		created[i] = texture_create_2d(_bitmap_format_alpha_8_color_8, _texture_layout_swizzled,
			64, 64, 0, 1, &pairs[i].texture);
		pairs[i].surface = D3DTexture_GetSurfaceLevel2(pairs[i].texture, 0);
	}
	TEST_CHECK("texture_create_2d", "two 64 x 64 textures (format 11 of row 0)",
		created[0] && created[1] && pairs[0].texture && pairs[1].texture);
	TEST_CHECK("texture_create_2d", "level 0 surfaces over them",
		pairs[0].surface && pairs[1].surface && pairs[0].surface->Data == pairs[0].texture->Data);
	D3DSURFACE_DESC description;
	D3DSurface_GetDesc(pairs[0].surface, &description);
	TEST_CHECK("texture_create_2d", "the surface reads 64 x 64 of g_texture_hardware_format_table[0][11]",
		description.Width == 64 && description.Height == 64 && description.Format == k_device_format_color);
	D3DTexture *linear = NULL;
	DWORD const size_640x480_pitch_2560 = 0x271df27f;
	TEST_CHECK("texture_create_2d", "a row 1 (linear) format: 0x12 for bitmap format 11",
		texture_create_2d(_bitmap_format_alpha_8_color_8, _texture_layout_linear, 640, 480, 0, 1, &linear) &&
		linear && ((linear->Format >> 8) & 0xff) == k_device_format_color_linear &&
		linear->Size == size_640x480_pitch_2560);
	D3DResource_Release(linear);
}

/* Alternate the two placeholder colours across the entire locked region. */
static void fill_placeholder(void *bits, long texels)
{
	word const colors[2] = { 0x0f00, 0xf0f0 };
	word *out = (word *)bits;
	for (long i = 0; i < texels; i++)
		out[i] = colors[i & 1];
}

/* placeholder_textures_create: the 4 x 4 texture, volume and cube, filled */
static void placeholder_textures(void)
{
	short const format = _bitmap_format_alpha_4_color_4;
	bool result = texture_create_2d(format, _texture_layout_swizzled, 4, 4, 0, 0, (D3DTexture **)&g_placeholder_flat_texture) &&
		texture_build_volume(0, format, 4, 4, 4, 0, (D3DVolumeTexture **)&g_placeholder_volume_texture) &&
		texture_build_cubemap(4, format, 0, 0, (D3DCubeTexture **)&g_placeholder_cube_texture);
	TEST_CHECK("texture_build_volume", "placeholder_textures_create's 4 x 4 x 4 volume", result && g_placeholder_volume_texture != NULL);
	TEST_CHECK("texture_build_cubemap", "placeholder_textures_create's 4 x 4 cube", result && g_placeholder_cube_texture != NULL);
	D3DLOCKED_RECT rectangle;
	D3DTexture_LockRect((D3DTexture *)g_placeholder_flat_texture, 0, &rectangle, NULL, 0);
	fill_placeholder(rectangle.pBits, 16);
	D3DTexture_UnlockRect((D3DTexture *)g_placeholder_flat_texture, 0);
	D3DLOCKED_BOX box;
	D3DVolumeTexture_LockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0, &box, NULL, 0);
	fill_placeholder(box.pBits, 64);
	D3DVolumeTexture_UnlockBox((D3DVolumeTexture *)g_placeholder_volume_texture, 0);
	bool faces = true;
	for (long face = 0; face < 6; face++)
	{
		D3DCubeTexture_LockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0, &rectangle, NULL, 0);
		faces = faces && rectangle.pBits != NULL && rectangle.Pitch == 8;
		if (rectangle.pBits)
			fill_placeholder(rectangle.pBits, 16);
		D3DCubeTexture_UnlockRect((D3DCubeTexture *)g_placeholder_cube_texture, (D3DCUBEMAP_FACES)face, 0);
	}
	TEST_CHECK("texture_build_cubemap", "six faces of 16 two-byte texels (placeholder_textures_create's fill)", faces);
	TEST_CHECK("texture_create_2d", "the 4 x 4 texture's 16 texels kept",
		((word const *)port_video_pointer(g_placeholder_flat_texture->Data))[15] == 0xf0f0);
}

/* lightmap_palettes_load: the map's palettes, then lightmap_palette_select and lightmap_palette_get_color */
static void lightmap_palettes(void)
{
	/* Build three 256-color palettes in device memory. The lightmap stores
	   their cached address, with the high bit set. Each color holds the palette
	   number in the high 16 bits and the entry number in the low 16 bits.
	   The low 16 bits of the lightmap tag index select instance 5.
	   The palette lookup uses only the low byte of the entry. */
	D3DTexture *store = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, k_device_format_color, D3DRTYPE_TEXTURE);
	dword *palettes = (dword *)port_video_pointer(store->Data);
	for (int i = 0; i < 3 * k_lightmap_palette_entries; i++)
		palettes[i] = 0x10000 * (i / k_lightmap_palette_entries) + (i % k_lightmap_palette_entries);
	static s_level_lightmap lightmap;
	static s_lightmap_tag_view tag;
	static s_structure_bsp_reference references[2];
	static s_loaded_scenario globals;
	enum { LIGHTMAP_INSTANCE = 5 };
	static s_tag_instance instances[8];
	lightmap.palette_count = 3;
	lightmap.palettes = (dword)palettes;
	tag.count = 1;
	tag.lighting = &lightmap;
	references[1].lightmap_tag_index = (1 << 16) | LIGHTMAP_INSTANCE;
	globals.structure_references = references;
	instances[LIGHTMAP_INSTANCE].bytes = (byte *)&tag;
	g_scenario_loaded_structure = 1;
	g_scenario = &globals;
	g_tag_instances = instances;
	lightmap_palettes_load();
	DWORD const palette_format_bits = 3u << 16, initial_references = 1;
	TEST_CHECK("lightmap_palettes_load", "three palette headers (XGSetPaletteHeader)",
		g_lightmap_palette_count == 3 &&
		g_lightmap_device_palettes.palettes[2].Common == (palette_format_bits | initial_references));
	TEST_CHECK("lightmap_palette_get_color", "palette 1, entry 5, read at data | 0x80000000", lightmap_palette_get_color(1, 5) == 0x10005);
	TEST_CHECK("lightmap_palette_get_color", "palette 2, entry 255", lightmap_palette_get_color(2, 0x1ff) == 0x200ff);
	lightmap_palette_select(2, 1);
	TEST_CHECK("lightmap_palette_select", "sets palette 1 on stage 2 (D3DDevice_SetPalette)", g_lightmap_stage_palette_indices[2] == 1);
	D3DResource_Release(store);
}

enum { SPRITE_WORDS = 0x2e, FIRST_REFUSED_WORDS = 0x800 };

/* Check that push_buffer_reserve gets fresh space past the buffer limit,
   refuses a request for 0x800 words and handles 5,000 successive reservations.
   Each repeated request is for 0x2e words, as in effect_sprite_draw_quad.
   Check that the word just past the requested space is writable too.
   EndPush still receives the pointer just past the requested words. */
static void push_buffer_space(void)
{
	dword *push = NULL;
	bool ok = push_buffer_reserve(&push, SPRITE_WORDS);
	TEST_CHECK("push_buffer_reserve", "0x2e words at the push pointer",
		ok && push != NULL && test_writable(push, (SPRITE_WORDS + 1) * sizeof(dword), 1));
	DWORD *words = (DWORD *)D3D__pDevice;
	D3DDevice_EndPush((DWORD *)push + SPRITE_WORDS);
	/* Put the pointer 0x40 words past the device's limit. In push_buffer_reserve.cpp the game
	   adds one word to the requested end and checks that it falls strictly below the limit
	   plus 0x80 words. A reservation can therefore end up to 126 words past the limit.
	   The pointer alone still leaves room, but the request for 0x7ff words forces a refill. */
	words[_device_push_current] = words[_device_push_limit] + 0x40 * sizeof(dword);
	ok = push_buffer_reserve(&push, FIRST_REFUSED_WORDS - 1);
	TEST_CHECK("push_buffer_reserve", "0x7ff words past the limit come from D3D::MakeRequestedSpace",
		ok && push != NULL && (DWORD)push < words[_device_push_limit] &&
		test_writable(push, FIRST_REFUSED_WORDS * sizeof(dword), 2));
	D3DDevice_EndPush((DWORD *)push + (FIRST_REFUSED_WORDS - 1));
	ok = push_buffer_reserve(&push, FIRST_REFUSED_WORDS);
	TEST_CHECK("push_buffer_reserve", "0x800 words is refused (null)", !ok && push == NULL);
	bool always = true;
	for (int i = 0; i < 5000 && always; i++)
	{
		ok = push_buffer_reserve(&push, SPRITE_WORDS);
		always = ok && push != NULL;
		if (always)
		{
			push[0] = i;
			push[SPRITE_WORDS] = i;
			D3DDevice_EndPush((DWORD *)push + SPRITE_WORDS);
		}
	}
	TEST_CHECK("push_buffer_reserve", "5000 reservations of 0x2e words", always);
}

/* small_render_targets_dispose and placeholder_textures_dispose: the releases. start is the video memory in use
   just after device creation */
static void releases(unsigned int start)
{
	small_render_targets_dispose();
	placeholder_textures_dispose();
	TEST_CHECK("small_render_targets_dispose", "surfaces and textures released, the globals cleared",
		!g_surface_resource_pairs.pairs[0].texture && !g_surface_resource_pairs.pairs[0].surface && !g_surface_resource_pairs.pairs[1].texture && !g_surface_resource_pairs.pairs[1].surface);
	TEST_CHECK("placeholder_textures_dispose", "the 4 x 4 resources released", !g_placeholder_flat_texture && !g_placeholder_volume_texture && !g_placeholder_cube_texture);
	/* stages 0, 1 and 3 still have the palette
	   render_device_initialize sets on all four: its last release leaves it
	   there, and it goes when no stage has it any more */
	D3DResource_Release(g_default_palette.palette);
	unsigned int held = video_used();
	for (DWORD stage = 0; stage < k_texture_stage_count; stage++)
	{
		D3DDevice_SetTexture(stage, NULL);
		D3DDevice_SetPalette(stage, NULL);
	}
	unsigned int end = video_used();
	TEST_CHECK("small_render_targets_dispose", "a palette released while stages have it stays until they get another", held > end);
	if (end != start)
		printf("video memory in use: %u at the start, %u at the end\n", start, end);
	TEST_CHECK("small_render_targets_dispose", "the device's memory is back where it started", end == start);
}

/* push_buffer_reserve with the push recorder on (graphics_record.c): the game's own space check asks the device
   every time, so the words that follow are counted under the game function that asked */
static void push_recorder(void)
{
	void *device = NULL;
	D3DPRESENT_PARAMETERS parameters = basic_parameters();
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	setenv("HALO2_PORT_PUSH_RECORD", "build/port/graphics/game_record_test.tsv", 1);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	DWORD *words = (DWORD *)D3D__pDevice;
	bool asked = words != NULL;
	for (int i = 0; i < 3 && asked; i++)
	{
		dword *push = NULL;
		bool ok = push_buffer_reserve(&push, SPRITE_WORDS);
		/* the recorder hands out the buffer's start + 0x80 words each
		   time; without asking, the pointer would be past the last
		   words written */
		asked = ok && push != NULL && (DWORD)push == words[_device_push_current] &&
			(DWORD)push == words[_device_push_limit] + 0x80 * sizeof(dword);
		if (asked)
		{
			push[0] = D3DPUSH_ENCODE(k_push_four_reals, 4);
			D3DDevice_EndPush((DWORD *)push + 5);
		}
	}
	D3DDevice_Swap(0);
	D3DDevice_Release();
	unsetenv("HALO2_PORT_PUSH_RECORD");
	remove("build/port/graphics/game_record_test.tsv");
	TEST_CHECK("push_buffer_reserve", "with the push recorder on, it asks the device every time (3 of 3)", asked);
}

int main()
{
	create_device();
	unsigned int const start = video_used();

	start_up_palette();
	small_render_targets();
	placeholder_textures();
	lightmap_palettes();
	push_buffer_space();
	releases(start);
	D3DDevice_Release();
	push_recorder();

	printf("done %d failures\n", test_failures);
	return test_end();
}
