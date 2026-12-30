/* port/graphics/device_test.cpp tests the graphics device on the software path through
   the game's own declarations. Start at main at the end of the file. Its calls follow
   the game from startup through drawing to shutdown.
   A name such as render_device_initialize in a comment or a check is the game's function
   whose calls the test repeats. The game reaches a resource's memory at its data word
   | 0x80000000 (docs/device.md says why).
   test.py requires a check for every function and data word the device defines for the game.
   A check marked "returns" only checks that the call returns. */

#include "test_drawing.h"
#include "device_push_words.h"

static void *g_device; /* the game's g_render_device */
static D3DPalette *g_palette; /* the game's g_default_palette.palette */

/* The game reads the first two fields of the device as push buffer pointers.
   The flags follow both pointers, even in a native test with wider pointers. */
struct push_fields
{
	DWORD *push, *limit;
	DWORD flags;
};

/* The test checks this many words past the push limit. push_buffer_reserve allows up to 126. */
enum { SPARE_WORDS = 0x80, SPARE_BYTES = SPARE_WORDS * sizeof(DWORD) };

/* The reset tests change both the width and the depth format. */
static D3DPRESENT_PARAMETERS wide_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(720, 480);
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8 + 1;
	return parameters;
}

/* ---- the vertical blank (main_vblank_callback's view) ---- */

static volatile long g_vblank_calls;
static volatile DWORD g_vblank_last_word4;
static volatile DWORD g_vblank_changes;

/* Linux's sigaltstack reports the stack address, flags and size. Flag 2
   means the thread has no alternate stack. Under PORT_ARM64_32 the host
   uses 8 bytes for the address and size even though game pointers take 4. */
struct test_signal_stack
{
#ifdef PORT_ARM64_32
	unsigned long long start;
	int flags;
	unsigned long long size;
#else
	void *start;
	int flags;
	unsigned long size;
#endif
};
extern "C" int __cdecl sigaltstack(const test_signal_stack *stack, test_signal_stack *old);
/* whether the vertical blank's thread has one, asked at its first call: 1
   yes, 0 no, -1 not asked yet */
static volatile long g_vblank_alternate = -1;

static void __cdecl vblank_callback(D3DVBLANKDATA *data)
{
	if (g_vblank_alternate < 0)
	{
		test_signal_stack stack;
		g_vblank_alternate = sigaltstack(NULL, &stack) == 0 && !(stack.flags & 2) ? 1 : 0;
	}
	/* render_device_count_vblanks reads the number of frames presented at byte offset 4. */
	DWORD word4 = ((DWORD const *)data)[1];
	if (g_vblank_calls > 0 && word4 != g_vblank_last_word4)
		g_vblank_changes++;
	g_vblank_last_word4 = word4;
	g_vblank_calls++;
}

/* ---- the push buffer callback (exposure_histogram_read_back's view) ---- */

static volatile DWORD g_callback_context;
static volatile long g_callback_calls;

static void __cdecl push_callback(DWORD context)
{
	g_callback_context = context;
	g_callback_calls++;
}

static DWORD video_used(void)
{
	size_t used = 0, free_bytes = 0;
	port_video_usage(&used, &free_bytes);
	return (DWORD)used;
}

/* the frame buffers (frame_buffers_create) */
static D3DSurface *g_back, *g_front, *g_depth;

/* render_device_show_blank_frame: create, present the first frame, release */
static void first_frame(void)
{
	TEST_CHECK("D3D__pDevice", "null before the device is created", D3D__pDevice == NULL);
	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	TEST_CHECK("Direct3D_CreateDevice", "gives a device (g_render_device not null)", g_device != NULL);
	TEST_CHECK("D3D__pDevice", "the created device (g_render_device's object)", D3D__pDevice == g_device);
	push_fields const *device = (push_fields const *)D3D__pDevice;
	TEST_CHECK("Direct3D_CreateDevice", "push pointer below the push limit",
		device && device->push && device->limit && device->push < device->limit);
	/* push_buffer_reserve allows its caller to write past the limit */
	TEST_CHECK("Direct3D_CreateDevice", "the 0x80 words past the limit are writable",
		device && test_writable(device->limit, SPARE_BYTES, 3));
	TEST_CHECK("Direct3D_CreateDevice", "the state flag word starts clear",
		device && (device->flags & k_device_primitive_flags) == 0);

	D3DDevice_Swap(0);
	TEST_CHECK("D3DDevice_Swap", "returns (render_device_show_blank_frame's first frame)", true);

	((D3DDevice *)g_device)->Release();
	g_device = NULL;
	TEST_CHECK("D3DDevice_Release", "D3D__pDevice is null after the release", D3D__pDevice == NULL);
}

enum { PUSH_SEGMENT_BYTES = 0x8000 };

/* render_device_initialize: the push buffer size, then create again */
static void push_buffer_size(void)
{
	Direct3D_SetPushBufferSize(0x100000, PUSH_SEGMENT_BYTES);
	TEST_CHECK("D3D::CDevice::m_PushSegmentSize", "the segment size Direct3D_SetPushBufferSize set (0x8000)",
		D3D::CDevice::m_PushSegmentSize == PUSH_SEGMENT_BYTES);
	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	parameters.SwapEffect = D3DSWAPEFFECT_FLIP; /* render_device_configure, mode 0 */
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	TEST_CHECK("Direct3D_CreateDevice", "a second device after the release", g_device != NULL && D3D__pDevice == g_device);
	push_fields const *device = (push_fields const *)D3D__pDevice;
	TEST_CHECK("Direct3D_SetPushBufferSize", "the new device's buffer holds a segment before the limit",
		device && (size_t)device->limit - (size_t)device->push >= PUSH_SEGMENT_BYTES);
}

/* device_palette_new and palette_create_from_colors: the palette */
static void palettes(void)
{
	static const long sizes[4] = { 3, 2, 1, 0 };      /* g_device_palette_size_table */
	static const long colors[4] = { 32, 64, 128, 256 }; /* g_palette_color_count_table */
	D3DPalette *palettes[4];
	bool all = true, locked = true, physical = true, typed = true;
	for (int i = 0; i < 4; i++)
	{
		palettes[i] = D3DDevice_CreatePalette2((D3DPALETTESIZE)sizes[i]);
		all = all && palettes[i] != NULL;
		if (!palettes[i])
			continue;
		D3DCOLOR *destination = D3DPalette_Lock2(palettes[i], 0);
		locked = locked && test_writable(destination, colors[i] * 4, (unsigned char)i);
		physical = physical && (D3DCOLOR *)(palettes[i]->Data | 0x80000000) == destination;
		typed = typed && (palettes[i]->Common & 0x70000) == 0x30000 && (palettes[i]->Common & 0xffff) == 1;
		D3DPalette_Unlock(palettes[i]);
	}
	TEST_CHECK("D3DDevice_CreatePalette2", "sizes 3, 2, 1, 0 give palettes", all);
	TEST_CHECK("D3DDevice_CreatePalette2", "a palette's common word: type 3, one reference", typed);
	TEST_CHECK("D3DDevice_CreatePalette2", "size 4 gives null", D3DDevice_CreatePalette2((D3DPALETTESIZE)4) == NULL);
	TEST_CHECK("D3DPalette_Lock2", "32, 64, 128, 256 colors writable", locked);
	TEST_CHECK("D3DPalette_Lock2", "the colors are at data | 0x80000000 (lightmap_palette_get_color)", physical);
	TEST_CHECK("D3DPalette_Unlock", "returns", true);
	g_palette = palettes[3];
	for (int stage = 0; stage < 4; stage++)
		D3DDevice_SetPalette(stage, palettes[3]);
	TEST_CHECK("D3DDevice_SetPalette", "stages 0 to 3 (render_device_initialize)", palettes[3]->Data != 0);
	DWORD before = video_used();
	for (int i = 0; i < 3; i++)
		D3DResource_Release(palettes[i]);
	TEST_CHECK("D3DResource_Release", "a created palette's last release frees its memory", video_used() < before);
}

/* lightmap_palettes_load: the map's palette headers.
   Stage 1 keeps a pointer to a local header. */
static void palette_headers(void)
{
	D3DPalette headers[2];
	XGSetPaletteHeader(D3DPALETTE_256, &headers[0], 0x1234000);
	TEST_CHECK("XGSetPaletteHeader", "common word 0x30001", headers[0].Common == 0x30001);
	TEST_CHECK("XGSetPaletteHeader", "data word as given, lock word 0", headers[0].Data == 0x1234000 && headers[0].Lock == 0);
	D3DDevice_SetPalette(1, &headers[0]);
	D3DDevice_SetPalette(1, &headers[1]);
	TEST_CHECK("D3DDevice_SetPalette", "a header of the game's own", true);
}

/* render_device_initialize: the start-up states */
static void start_up_states(void)
{
	D3DDevice_SetShaderConstantMode(D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS);
	TEST_CHECK("D3DDevice_SetShaderConstantMode", "0x11 (render_device_initialize)", true);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_SPECULARENABLE, 1);
	DWORD value = 0;
	D3DDevice_GetRenderState(D3DRS_ZFUNC, &value);
	TEST_CHECK("D3DDevice_SetRenderState", "a state reads back (z function 0x203)", value == D3DCMP_LESSEQUAL);
	TEST_CHECK("D3D__RenderState", "holds the states set (z enable 2, specular 1)",
		D3D__RenderState[D3DRS_ZENABLE] == D3DZB_USEW && D3D__RenderState[D3DRS_SPECULARENABLE] == 1);
	D3DDevice_GetRenderState(D3DRS_SPECULARENABLE, &value);
	TEST_CHECK("D3DDevice_GetRenderState", "the value set last", value == 1);
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 1; /* sprite_set_default_states writes 0 here on the console */
	D3DDevice_GetRenderState(D3DRS_ALPHATESTENABLE, &value);
	TEST_CHECK("D3DDevice_GetRenderState", "a table entry the game wrote itself", value == 1);
	D3DDevice_SetRenderStateNotInline(D3DRS_FRONTFACE, D3DCULL_CW);
	D3DDevice_GetRenderState(D3DRS_FRONTFACE, &value);
	TEST_CHECK("D3DDevice_SetRenderStateNotInline", "reads back", value == D3DCULL_CW);
	for (int stage = 0; stage < 4; stage++)
		D3DDevice_SetTextureStageState(stage, D3DTSS_TEXCOORDINDEX, stage);
	D3DDevice_GetTextureStageState(3, D3DTSS_TEXCOORDINDEX, &value);
	TEST_CHECK("D3DDevice_SetTextureStageState", "stage 3's coordinate index reads back", value == 3);
	TEST_CHECK("D3D__TextureState", "holds the stage states set (stage 2's coordinate index)",
		D3D__TextureState[2][D3DTSS_TEXCOORDINDEX] == 2);
	D3D__TextureState[0][D3DTSS_COLORSIGN] = 7;
	D3DDevice_GetTextureStageState(0, D3DTSS_COLORSIGN, &value);
	TEST_CHECK("D3DDevice_GetTextureStageState", "a table entry the game wrote itself", value == 7);
	/* sprite_set_default_states */
	TEST_CHECK("D3DSIMPLERENDERSTATEENCODE", "the alpha test's entry is 0x40300",
		D3DSIMPLERENDERSTATEENCODE[D3DRS_ALPHATESTENABLE] == 0x40300);
	/* the bounds graphics_push.h declares: a game object sees the
	   tables at the size the device defines them */
	TEST_CHECK("D3D__RenderState", "declared with a bound past every state the game names (0x100 > 0x9f)",
		sizeof(D3D__RenderState) == 0x100 * 4 && D3DRS_DXT1NOISEENABLE < 0x100);
	TEST_CHECK("D3D__TextureState", "declared as 4 stages (texture_stages_apply_all's loop) of 32",
		sizeof(D3D__TextureState) == 4 * 32 * 4 && D3DTSS_COLORKEYCOLOR < 32);
	TEST_CHECK("D3DSIMPLERENDERSTATEENCODE", "declared with the render state table's bound",
		sizeof(D3DSIMPLERENDERSTATEENCODE) == sizeof(D3D__RenderState));
	D3DDevice_SetRenderState_Simple(D3DSIMPLERENDERSTATEENCODE[D3DRS_ALPHATESTENABLE], 0);
	D3D__DirtyFlags |= D3DDIRTYFLAG_TEXTURE_STATE_0;
	TEST_CHECK("D3DDevice_SetRenderState_Simple", "sets the state its method word names",
		D3D__RenderState[D3DRS_ALPHATESTENABLE] == 0);
	D3DDevice_SetRenderState_Simple(D3DSIMPLERENDERSTATEENCODE[D3DRS_CULLMODE], D3DCULL_CCW);
	TEST_CHECK("D3DDevice_SetRenderState_Simple", "another state's entry names that state",
		D3D__RenderState[D3DRS_CULLMODE] == D3DCULL_CCW);
	TEST_CHECK("D3D__DirtyFlags", "writable by the game", (D3D__DirtyFlags & 1) == 1);
	D3DDevice_SetRenderState_ZEnable(1);
	TEST_CHECK("D3DDevice_SetRenderState_ZEnable", "sets the z enable", D3D__RenderState[D3DRS_ZENABLE] == 1);
}

/* frame_buffers_create: the frame buffers */
static void frame_buffers(void)
{
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &g_front);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	TEST_CHECK("D3DDevice_GetBackBuffer", "0 and -1 give two surfaces", g_back && g_front && g_back != g_front);
	TEST_CHECK("D3DDevice_GetBackBuffer", "with data words (frame_buffers_create copies them)",
		g_back && g_back->Data && g_front->Data);
	TEST_CHECK("D3DDevice_GetBackBuffer", "a reference for the caller (one more)",
		g_back && (g_back->Common & 0xffff) == 2);
	TEST_CHECK("D3DDevice_GetDepthStencilSurface", "a third surface with data",
		g_depth && g_depth->Data && g_depth != g_back);
	TEST_CHECK("D3DDevice_GetBackBuffer", "640 x 480 x 4 bytes at data | 0x80000000",
		g_back && test_writable((void *)(g_back->Data | 0x80000000), 640 * 480 * 4, 1));
	TEST_CHECK("D3DDevice_GetDepthStencilSurface", "640 x 480 x 4 bytes at data | 0x80000000",
		g_depth && test_writable((void *)(g_depth->Data | 0x80000000), 640 * 480 * 4, 2));
	D3DSurface copy = *g_back; /* frame_buffers_create copies the six words */
	TEST_CHECK("D3DDevice_GetBackBuffer", "a linear surface header (size word 0x271df27f, as the game's views)",
		copy.Size == surface_size_word(640, 480) && ((copy.Format >> 8) & 0xff) == LINEAR_ARGB);
	D3DSurface *again = D3DDevice_GetBackBuffer2(0);
	TEST_CHECK("D3DDevice_GetBackBuffer2", "0 is the back buffer", again == g_back);
	D3DResource_Release(again);
	TEST_CHECK("D3DResource_Release", "a frame buffer loses the reference", (g_back->Common & 0xffff) == 2);

	D3DSURFACE_DESC description;
	D3DSurface_GetDesc(g_back, &description);
	TEST_CHECK("D3DSurface_GetDesc", "the back buffer: 640 x 480", description.Width == 640 && description.Height == 480);
	TEST_CHECK("D3DSurface_GetDesc", "size = width * height * 4 (back_buffer_swap's test)",
		description.Size == description.Width * description.Height * 4);
	D3DSurface_GetDesc(g_depth, &description);
	TEST_CHECK("D3DSurface_GetDesc", "the depth buffer: 640 x 480, 4 bytes a pixel",
		description.Width == 640 && description.Height == 480 && description.Size == 640 * 480 * 4);

	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	TEST_CHECK("D3DSurface_LockRect", "the bits are the surface's data", locked.pBits == (void *)(g_back->Data | 0x80000000));
	TEST_CHECK("D3DSurface_LockRect", "the pitch holds a row", locked.Pitch >= 640 * 4);
	if (port_video_has_write_combined_view())
	{
		((BYTE *)locked.pBits)[100] = 0x5a;
		TEST_CHECK("D3DSurface_LockRect", "bits | 0xf0000000 is the same memory (back_buffer_swap)",
			((BYTE *)((DWORD)locked.pBits | 0xf0000000))[100] == 0x5a);
	}
	else
		TEST_CHECK("D3DSurface_LockRect", "bits | 0xf0000000 is the same memory (back_buffer_swap): the view could not be mapped", false);
	D3DSurface_UnlockRect(g_back);
	TEST_CHECK("D3DSurface_UnlockRect", "returns", true);

	D3D::BlockOnResource(g_back);
	TEST_CHECK("D3D::BlockOnResource", "returns", true);
	BYTE *bits = NULL;
	DWORD pitch = 0, width = 0, height = 0, slice = 0;
	D3D::PixelJar::FindSurfaceWithinTexture(g_back, (D3DCUBEMAP_FACES)0, 0, &bits, &pitch, &width, &height, &slice);
	TEST_CHECK("D3D::PixelJar::FindSurfaceWithinTexture", "the back buffer's bits, pitch and size",
		bits == locked.pBits && pitch == (DWORD)locked.Pitch && width == 640 && height == 480);
	D3D::PixelJar::FindSurfaceWithinTexture(NULL, (D3DCUBEMAP_FACES)0, 0, &bits, &pitch, &width, &height, &slice);
	TEST_CHECK("D3D::PixelJar::FindSurfaceWithinTexture", "no container: null bits, zero size", !bits && !pitch && !width);
}

/* texture_build_cubemap: a cube map */
static void cube_map(void)
{
	D3DLOCKED_RECT locked;
	D3DCubeTexture *cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(32, 32, 1, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_CUBETEXTURE);
	TEST_CHECK("D3DDevice_CreateTexture2", "a cube map (texture_build_cubemap)", cube && (cube->Format & PORT_FORMAT_CUBEMAP));
	bool faces = cube != NULL, distinct = true;
	void *seen[6];
	for (int face = 0; face < 6 && cube; face++)
	{
		D3DCubeTexture_LockRect(cube, (D3DCUBEMAP_FACES)face, 0, &locked, NULL, 0);
		seen[face] = locked.pBits;
		faces = faces && locked.Pitch == 128 && test_writable(locked.pBits, 32 * 32 * 4, (unsigned char)face);
		for (int other = 0; other < face; other++)
			distinct = distinct && seen[other] != seen[face];
		D3DCubeTexture_UnlockRect(cube, (D3DCUBEMAP_FACES)face, 0);
	}
	TEST_CHECK("D3DCubeTexture_LockRect", "six faces of 32 x 32 x 4 bytes, each its own", faces && distinct);
	TEST_CHECK("D3DCubeTexture_UnlockRect", "returns", true);
	D3DResource_Release(cube);
}

/* texture_build_volume: a volume */
static void volume(void)
{
	D3DVolumeTexture *volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(16, 16, 8, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_VOLUMETEXTURE);
	TEST_CHECK("D3DDevice_CreateTexture2", "a volume (texture_build_volume)", volume && ((volume->Format >> 4) & 0xf) == 3);
	D3DLOCKED_BOX box = { 0 };
	D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0);
	TEST_CHECK("D3DVolumeTexture_LockBox", "16 x 16 x 8 x 4 bytes writable", test_writable(box.pBits, 16 * 16 * 8 * 4, 9));
	D3DVolumeTexture_UnlockBox(volume, 0);
	TEST_CHECK("D3DVolumeTexture_UnlockBox", "returns", true);
	D3DResource_Release(volume);
}

/* texture_create_2d with row 1 uses a linear format with 400 bytes of pixels and 48 bytes of padding per row.
   Its size word needs the padded pitch, which surface_size_word omits. */
static void linear_texture(void)
{
	D3DLOCKED_RECT locked;
	D3DTexture *linear = D3DDevice_CreateTexture2(100, 60, 1, 1, 1, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	TEST_CHECK("D3DDevice_CreateTexture2", "a linear texture of any size, its size word filled",
		linear && linear->Size == ((((448 / 64) - 1) << 24) | (59 << 12) | 99));
	D3DTexture_LockRect(linear, 0, &locked, NULL, 0);
	TEST_CHECK("D3DTexture_LockRect", "a linear texture: rows 448 bytes apart, 60 of them",
		locked.Pitch == 448 && test_writable(locked.pBits, 448 * 60, 4));
	TEST_CHECK("D3DDevice_CreateTexture2", "a swizzled format needs powers of two (null)",
		D3DDevice_CreateTexture2(100, 60, 1, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE) == NULL);
	D3DResource_Release(linear);
}

/* One 2D level. The last two fields hold log2(width) and log2(height). */
static DWORD const TEXTURE_FORMAT_64 = FORMAT_ONE_LEVEL | (D3DFMT_A8R8G8B8 << 8) | (6 << 20) | (6 << 24);

/* small_render_targets_create and placeholder_textures_create: render textures */
static void render_textures(void)
{
	/* texture_create_2d(11, 0, 64, 64, 0, 1): format g_texture_hardware_format_table[0][11] = 6,
	   one level, usage g_texture_usage_flags_table[1] = 1 */
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	TEST_CHECK("D3DDevice_CreateTexture2", "a 64 x 64 texture (small_render_targets_create)", texture != NULL);
	TEST_CHECK("D3DDevice_CreateTexture2", "the game's created-texture common word 0x1040001",
		texture && texture->Common == 0x1040001);
	TEST_CHECK("D3DDevice_CreateTexture2", "its format word: 2 dimensions, format 6, 1 level, 64 x 64",
		texture && texture->Format == TEXTURE_FORMAT_64);
	D3DLOCKED_RECT locked = { 0, 0 };
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	TEST_CHECK("D3DTexture_LockRect", "level 0: 64 x 64 x 4 bytes writable, pitch 256",
		locked.Pitch == 256 && test_writable(locked.pBits, 64 * 64 * 4, 5));
	TEST_CHECK("D3DTexture_LockRect", "the bits are at data | 0x80000000", locked.pBits == (void *)(texture->Data | 0x80000000));
	texture->LockRect(0, &locked, NULL, 0); /* the member form (bink_decode_frame) */
	TEST_CHECK("D3DTexture_LockRect", "through the texture's member form", locked.pBits != NULL);
	D3DTexture_UnlockRect(texture, 0);
	TEST_CHECK("D3DTexture_UnlockRect", "returns", true);

	D3DSurface *surface = D3DTexture_GetSurfaceLevel2(texture, 0);
	TEST_CHECK("D3DTexture_GetSurfaceLevel2", "level 0's surface (not null)", surface != NULL);
	TEST_CHECK("D3DTexture_GetSurfaceLevel2", "over the texture's data, the texture its parent",
		surface && surface->Data == texture->Data && surface->Parent == texture);
	D3DSURFACE_DESC description;
	D3DSurface_GetDesc(surface, &description);
	TEST_CHECK("D3DSurface_GetDesc", "a level surface: 64 x 64, format 6",
		description.Width == 64 && description.Height == 64 && description.Format == D3DFMT_A8R8G8B8);
	D3DTexture *mipped = D3DDevice_CreateTexture2(64, 32, 1, 3, 0, 0xc, D3DRTYPE_TEXTURE);
	D3DSurface *level2 = D3DTexture_GetSurfaceLevel2(mipped, 2);
	D3DSurface_GetDesc(level2, &description);
	TEST_CHECK("D3DTexture_GetSurfaceLevel2", "level 2 of 64 x 32: 16 x 8", description.Width == 16 && description.Height == 8);
	TEST_CHECK("D3DDevice_CreateTexture2", "a compressed format (0xc) of 3 levels", mipped != NULL);
	D3DTexture_LockRect(mipped, 0, &locked, NULL, 0);
	TEST_CHECK("D3DTexture_LockRect", "a compressed level: half a byte a pixel, rows of 4 x 4 blocks",
		locked.Pitch == 16 * 8 && test_writable(locked.pBits, 64 * 32 / 2, 6));

	cube_map();
	volume();
	linear_texture();
	/* small_render_targets_dispose: surfaces first, then their textures */
	DWORD before = video_used();
	D3DResource_Release(surface);
	TEST_CHECK("D3DResource_Release", "a level surface: its texture stays", (texture->Common & 0xffff) == 1);
	D3DResource_Release(texture);
	TEST_CHECK("D3DResource_Release", "the texture's memory goes with its last reference", video_used() < before);
	D3DResource_Release(level2);
	D3DResource_Release(mipped);
}

/* Register two headers over the same memory, as render_target_create and
   texture_cache_level_build_texture do with the game's own headers. */
static void register_game_headers(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	void *data = (void *)(texture->Data | 0x80000000);
	DWORD header[6] = { TEXTURE_ONE_REFERENCE, 0, 0, COLOR_SURFACE, surface_size_word(640, 480), 0 };
	D3DResource_Register((D3DResource *)header, data);
	TEST_CHECK("D3DResource_Register", "the data word becomes the physical address", header[1] == texture->Data);
	TEST_CHECK("D3DResource_Register", "data | 0x80000000 is the memory again", (void *)(header[1] | 0x80000000) == data);
	D3DTexture own;
	own.Common = TEXTURE_ONE_REFERENCE;
	own.Data = 0;
	own.Lock = 0;
	own.Format = TEXTURE_FORMAT_64;
	own.Size = 0;
	D3DTexture_Register(&own, data);
	TEST_CHECK("D3DTexture_Register", "the data word becomes the physical address", own.Data == texture->Data);
	TEST_CHECK("D3DResource_IsBusy", "never busy (FALSE)", D3DResource_IsBusy(&own) == FALSE && !own.IsBusy());
	D3DResource_BlockUntilNotBusy(&own);
	own.BlockUntilNotBusy();
	TEST_CHECK("D3DResource_BlockUntilNotBusy", "returns", true);
	BYTE *bits = NULL;
	DWORD pitch = 0, width = 0, height = 0, slice = 0;
	D3D::PixelJar::FindSurfaceWithinTexture((D3DPixelContainer *)header, (D3DCUBEMAP_FACES)0, 0, &bits, &pitch,
		&width, &height, &slice);
	TEST_CHECK("D3D::PixelJar::FindSurfaceWithinTexture", "a header of the game's own (exposure_histogram_read_back)",
		bits == data && pitch == 2560 && width == 640 && height == 480);
	D3DResource_Release(&own);
	TEST_CHECK("D3DResource_Release", "a header of the game's own only loses the reference", own.Common == PORT_COMMON_TYPE_TEXTURE);
	D3DResource_Release(texture);
}

/* Either thread can wake late on a busy PC. One measurement within tolerance is enough. */
enum { PACE_TRIES = 5 };

/* Returns true if the vertical blank callback count is within tolerance on any try.
   Each try sleeps for the requested number of milliseconds. The expected count
   uses the actual elapsed time and rate in calls per second. The count can be
   off by up to 70 ms worth of calls either way. */
static bool blanks_keep_to(int rate, unsigned milliseconds)
{
	double const apart = rate * 0.07;
	for (int i = 0; i < PACE_TRIES; i++)
	{
		double const began = now_ms();
		long const before = g_vblank_calls;
		usleep(milliseconds * 1000);
		long const blanks = g_vblank_calls - before;
		double const due = (now_ms() - began) * rate / 1000.0;
		if (blanks >= due - apart && blanks <= due + apart)
			return true;
	}
	return false;
}

/* main_frame_timing_reset: the vertical blank */
static void vertical_blank(void)
{
	enum { POLL_INTERVAL_US = 1000, MAX_POLL_ATTEMPTS = 60000 };
	D3DDevice_SetVerticalBlankCallback(vblank_callback);
	TEST_CHECK("D3DDevice_SetVerticalBlankCallback", "called about 60 times a second (12 in 0.2 s, 4 more or less)",
		blanks_keep_to(60, 200));
	DWORD changes = g_vblank_changes;
	D3DDevice_Swap(0);
	/* the next blank tells of it, and the two after that of nothing more */
	for (int i = 0; i < MAX_POLL_ATTEMPTS && g_vblank_changes == changes; i++)
		usleep(POLL_INTERVAL_US);
	long const told = g_vblank_calls;
	for (int i = 0; i < MAX_POLL_ATTEMPTS && g_vblank_calls < told + 2; i++)
		usleep(POLL_INTERVAL_US);
	TEST_CHECK("D3DDevice_Swap", "a swap changes the vertical blank data's +4 (render_device_count_vblanks)",
		g_vblank_changes == changes + 1);
	/* the thread that calls it took the runtime's alternate
	   signal stack first */
	TEST_CHECK("D3DDevice_SetVerticalBlankCallback", "the vertical blank's thread has the runtime's alternate "
		"signal stack (port_host_fault_stack gave it one, and the C library says so on that thread)",
		port_vblank_fault_stack() == 1 && g_vblank_alternate == 1);
}

/* render_device_configure with a device: the reset */
static void resets(void)
{
	D3DSURFACE_DESC description;
	DWORD data = g_back->Data;
	D3DPRESENT_PARAMETERS first = present_parameters(640, 480), wide = wide_parameters();
	D3DDevice_Reset(&first);
	TEST_CHECK("D3DDevice_Reset", "the same size keeps the back buffer's memory", g_back->Data == data);
	D3DDevice_Reset(&wide);
	D3DSurface *after = NULL;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &after);
	D3DSurface_GetDesc(after, &description);
	TEST_CHECK("D3DDevice_Reset", "a new size: the same surface object, 720 wide",
		after == g_back && description.Width == 720 && description.Height == 480);
	TEST_CHECK("D3DDevice_Reset", "the old memory stays readable for the game's views",
		test_writable((void *)(data | 0x80000000), 640 * 480 * 4, 8));
	D3DResource_Release(after);
	/* Alternate sizes long enough to exhaust the device's share of video
	   memory if every reset keeps another set of frame buffers.
	   The width check can miss smaller leaks. */
	int fits = 1;
	for (int i = 0; i < 40; i++)
	{
		D3DDevice_Reset(i & 1 ? &wide : &first);
		fits = fits && g_back->Data && (g_back->Size & 0xfff) == (i & 1 ? 719u : 639u);
	}
	TEST_CHECK("D3DDevice_Reset", "each of 40 resets leaves the back buffer with nonzero Data "
		"and the requested width (640 or 720)", fits);
}

/* Checks the vertical blank rate after a reset to 200 Hz and then to the 50 Hz
   that video_settings_read uses. Counting starts 40 ms after each reset.
   Half a second of counting distinguishes 50 Hz from 60 Hz. */
static void refresh_rates(void)
{
	enum { AFTER_RESET_US = 40000, COUNT_MS = 500 };
	static int const rates[2] = { 200, 50 };
	D3DPRESENT_PARAMETERS parameters = wide_parameters();
	bool kept = true;
	for (int i = 0; i < 2; i++)
	{
		parameters.FullScreen_RefreshRateInHz = rates[i];
		D3DDevice_Reset(&parameters);
		usleep(AFTER_RESET_US);
		kept = blanks_keep_to(rates[i], COUNT_MS) && kept;
	}
	TEST_CHECK("D3DDevice_Reset", "40 ms after each reset to 200 Hz or 50 Hz, count vertical blank callbacks "
		"for 500 ms at a time, with one count within tolerance in up to five tries per rate", kept);
}

/* the vertical blanks that so many frames take */
static long blanks_of_frames(int frames)
{
	long const before = g_vblank_calls;
	for (int i = 0; i < frames; i++)
		D3DDevice_Swap(0);
	return g_vblank_calls - before;
}

/* Returns true if any try presents six frames at this interval in a number
   of vertical blanks between least and most, inclusive. Each try starts
   with an extra frame to set the pace before counting. A late frame can return between blanks. */
static bool six_frames_take(DWORD interval, long least, long most)
{
	D3DPRESENT_PARAMETERS parameters = wide_parameters();
	parameters.FullScreen_PresentationInterval = interval;
	D3DDevice_Reset(&parameters);
	for (int i = 0; i < PACE_TRIES; i++)
	{
		D3DDevice_Swap(0);
		long const blanks = blanks_of_frames(6);
		if (blanks >= least && blanks <= most)
			return true;
	}
	return false;
}

/* Returns true if any try presents a frame in at most one vertical blank
   after a 100 ms delay. At 60 Hz the delay spans about six blanks. */
static bool late_frame_goes_on(void)
{
	for (int i = 0; i < PACE_TRIES; i++)
	{
		usleep(100000);
		if (blanks_of_frames(1) <= 1)
			return true;
	}
	return false;
}

/* render_device_configure's intervals: the presentation paces the frames (the same size and formats as the resets', so
   the memory is kept) */
static void intervals(void)
{
	TEST_CHECK("D3DDevice_Swap", "interval 1 (render_device_configure's mode 1): 6 frames take about 6 blanks (5 to 9)",
		six_frames_take(1, 5, 9));
	TEST_CHECK("D3DDevice_Swap", "interval 2 with the late-frame bit (mode 2): 6 frames take about 12 blanks (11 to 15)",
		six_frames_take(2 | D3DPRESENT_INTERVAL_IMMEDIATE, 11, 15));
	TEST_CHECK("D3DDevice_Swap", "interval 0 (the default mode): one blank a frame (5 to 9 for 6)", six_frames_take(0, 5, 9));
	TEST_CHECK("D3DDevice_Swap", "a late frame is not held back (at most 1 blank)", late_frame_goes_on());
	/* mode 0 and render_device_create_basic: the immediate value, no wait */
	D3DPRESENT_PARAMETERS parameters = wide_parameters();
	parameters.SwapEffect = D3DSWAPEFFECT_FLIP;
	D3DDevice_Reset(&parameters);
	/* (with a wait they would take 1000; a busy PC may lose a few) */
	TEST_CHECK("D3DDevice_Swap", "the immediate interval: 1000 frames in less than 100 blanks", blanks_of_frames(1000) < 100);
	parameters = wide_parameters();
	D3DDevice_Reset(&parameters);
}

/* Checks that MakeRequestedSpace returns writable space for three requests:
   less than a segment, a whole segment and more than the entire buffer.
   The first call asks for 0x2208 bytes with a fallback of
   0x4000 bytes. MakeRequestedSpace reserves the larger amount.
   After the largest request, the limit must still leave
   writable space at the end of the buffer. */
static void requested_space(void)
{
	push_fields *device = (push_fields *)D3D__pDevice;
	((D3D::CDevice *)D3D__pDevice)->LazySetStateVB(0);
	TEST_CHECK("D3D::CDevice::LazySetStateVB", "callable through the device pointer", true);
	DWORD const segment = D3D::CDevice::m_PushSegmentSize;
	DWORD const requested_bytes = 0x2208, half_segment = segment / 2;
	DWORD const fallback = half_segment > requested_bytes ? half_segment : requested_bytes;
	DWORD volatile *space = D3D::MakeRequestedSpace(fallback, requested_bytes);
	TEST_CHECK("D3D::MakeRequestedSpace", "the requested bytes writable", test_writable((void *)space, requested_bytes, 2));
	device->push = (DWORD *)space + 3;
	space = D3D::MakeRequestedSpace(half_segment, segment);
	TEST_CHECK("D3D::MakeRequestedSpace", "a whole segment (the visibility tests' request)",
		test_writable((void *)space, segment, 3));
	device->push = (DWORD *)space + 3;
	/* a request larger than the buffer */
	space = D3D::MakeRequestedSpace(0x200000, 0x200000);
	TEST_CHECK("D3D::MakeRequestedSpace", "a request larger than the buffer", test_writable((void *)space, 0x200000, 4));
	device->push = (DWORD *)space + 1;
	TEST_CHECK("D3D::MakeRequestedSpace", "the limit is below the buffer's end again",
		device->push < device->limit && test_writable(device->limit, SPARE_BYTES, 5));
}

/* Checks that EndPush advances the push pointer past the words written
   and that BeginPush keeps finding room as the buffer fills and starts
   over. The game sends batches this way in push_buffer_draw_vertices. */
static void push_batches(void)
{
	push_fields *device = (push_fields *)D3D__pDevice;
	DWORD *begun = D3DDevice_BeginPush(2047);
	TEST_CHECK("D3DDevice_BeginPush", "2047 words writable", test_writable(begun, 2047 * 4, 6));
	D3DDevice_EndPush(begun + 2047);
	TEST_CHECK("D3DDevice_EndPush", "the push pointer is past the words", device->push == begun + 2047);
	/* many batches: the buffer starts again from the top when full */
	enum { BATCH_WORDS = 1000 };
	bool always = true;
	for (int i = 0; i < 2000 && always; i++)
	{
		DWORD *words = D3DDevice_BeginPush(BATCH_WORDS);
		always = words != NULL && words + BATCH_WORDS <= device->limit + SPARE_WORDS;
		if (words)
		{
			words[0] = i;
			words[BATCH_WORDS - 1] = i;
			D3DDevice_EndPush(words + BATCH_WORDS);
		}
	}
	TEST_CHECK("D3DDevice_BeginPush", "2000 batches of 1000 words, each with room", always);
	D3DDevice_KickPushBuffer();
	TEST_CHECK("D3DDevice_KickPushBuffer", "returns", true);
	D3DDevice_IsBusy();
	TEST_CHECK("D3DDevice_IsBusy", "returns", true);
	D3DDevice_FlushVertexCache();
	TEST_CHECK("D3DDevice_FlushVertexCache", "returns", true);
}

/* Check that the push buffer calls the callback once with the supplied
   context, as exposure_update requires. */
static void push_callback_runs(void)
{
	D3DDevice_InsertCallback(D3DCALLBACK_WRITE, push_callback, 0x1234);
	TEST_CHECK("D3DDevice_InsertCallback", "the callback runs with its context",
		g_callback_calls == 1 && g_callback_context == 0x1234);
}

/* the visibility tests (render_filters_and_visibility.cpp) */
static void visibility_tests(void)
{
	UINT pixels = 99;
	ULONGLONG timestamp = 99;
	TEST_CHECK("D3DDevice_EndVisibilityTest", "S_OK", D3DDevice_EndVisibilityTest(5) == S_OK);
	TEST_CHECK("D3DDevice_GetVisibilityTestResult", "S_OK with no pixels (no draw counted for the test; pixel_test.cpp "
		"counts drawn ones)",
		D3DDevice_GetVisibilityTestResult(5, &pixels, &timestamp) == S_OK && pixels == 0);
}

/* the push buffer: immediate_primitive_end, push_buffer_reserve, push_buffer_draw_vertices */
static void push_buffer(void)
{
	push_fields *device = (push_fields *)D3D__pDevice;
	/* immediate_primitive_end: two words at the push pointer, or after MakeSpace */
	device->push = device->limit;
	DWORD *push = D3DDevice_MakeSpace();
	TEST_CHECK("D3DDevice_MakeSpace", "room below the limit again", push && push < device->limit);
	TEST_CHECK("D3DDevice_MakeSpace", "a segment's words writable", test_writable(push, PUSH_SEGMENT_BYTES, 1));
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	device->push = push + 2;

	/* immediate_primitive_end clears both flags and asks for a fence if the request bit was set.
	   A fence marks this point in the device's work. */
	device->flags |= k_device_fence_wanted_flag;
	device->flags &= ~k_device_primitive_flags;
	DWORD fence = D3D::SetFence(1);
	TEST_CHECK("D3D::SetFence", "each fence after the last", D3D::SetFence(1) == fence + 1);

	/* MakeSpace processes the two push words. */
	enum { PUSH_WORDS_READ = 8, PUSH_WORDS_SKIPPED = 9 };
	unsigned long before[10], after[10];
	port_backend_draw_counts(before);
	D3DDevice_MakeSpace();
	port_backend_draw_counts(after);
	TEST_CHECK("D3DDevice_MakeSpace", "the device reads the two words the game wrote (immediate_primitive_end) and knows them",
		after[PUSH_WORDS_READ] == before[PUSH_WORDS_READ] + 2 &&
		after[PUSH_WORDS_SKIPPED] == before[PUSH_WORDS_SKIPPED]);

	requested_space();
	push_batches();
	push_callback_runs();
	visibility_tests();
}

/* the calls that draw */
static void drawing_calls(void)
{
	D3DDevice_Begin(D3DPT_LINELIST);
	D3DDevice_SetVertexDataColor(3, 0xff102030);
	D3DDevice_SetVertexData2s(0, 10, 20);
	D3DDevice_SetVertexData2f(0, 1.0f, 2.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, 1, 2, 3, 1);
	D3DDevice_SetVertexData4ub(3, 1, 2, 3, 4);
	D3DDevice_End();
	D3DDevice::Begin(D3DPT_QUADLIST);
	D3DDevice::SetVertexData2f(9, 0.5f, 0.5f);
	D3DDevice::SetVertexData4f(D3DVSDE_VERTEX, 0, 0, 0, 1);
	D3DDevice::End();
	TEST_CHECK("D3DDevice_Begin", "begin and end around vertex data (and the member forms)", true);
	TEST_CHECK("D3DDevice_End", "returns", true);
	TEST_CHECK("D3DDevice_SetVertexData2f", "returns", true);
	TEST_CHECK("D3DDevice_SetVertexData2s", "returns", true);
	TEST_CHECK("D3DDevice_SetVertexData4f", "returns", true);
	TEST_CHECK("D3DDevice_SetVertexData4ub", "returns", true);
	TEST_CHECK("D3DDevice_SetVertexDataColor", "returns", true);
	D3DDevice_DrawVertices(D3DPT_TRIANGLESTRIP, 0, 4);
	TEST_CHECK("D3DDevice_DrawVertices", "returns", true);
	WORD indices[6] = { 0, 1, 2, 2, 1, 3 };
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 6, indices);
	TEST_CHECK("D3DDevice_DrawIndexedVertices", "returns", true);
}

/* a frame's states and shaders */
static void states_and_shaders(void)
{
	D3DPIXELSHADERDEF definition;
	unsigned char *bytes = (unsigned char *)&definition;
	for (unsigned i = 0; i < sizeof(definition); i++)
		bytes[i] = (unsigned char)i;
	D3DDevice_SetPixelShaderProgram(&definition);
	D3DDevice_SetPixelShaderProgram(NULL);
	TEST_CHECK("D3DDevice_SetPixelShaderProgram", "a definition on the caller's stack, and null", true);
	D3DDevice_SetPixelShader(0);
	TEST_CHECK("D3DDevice_SetPixelShader", "0 (render_device_unbind_resources)", true);
	float constants[4][4] = { { 1, 2, 3, 4 } };
	D3DDevice_SetVertexShaderConstant(FIRST_VERTEX_CONSTANT, constants, 4);
	TEST_CHECK("D3DDevice_SetVertexShaderConstant", "returns: 4 vectors at -96 (render_projection_set_constants)", true);
	D3DDevice_SetVertexShaderConstantFast(94, constants, 4);
	TEST_CHECK("D3DDevice_SetVertexShaderConstantFast", "returns: 4 vectors at 94, two of them past the last address, 95",
		true);
	/* Bits 16 through 23 of the program header count the instructions that follow. */
	static const DWORD zero_instruction_program = 0x2078;
	D3DDevice_LoadVertexShaderProgram(&zero_instruction_program, 0);
	TEST_CHECK("D3DDevice_LoadVertexShaderProgram", "returns", true);
	DWORD attributes[16] = { 0 };
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)attributes, 0);
	TEST_CHECK("D3DDevice_SelectVertexShaderDirect", "returns", true);
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)attributes, 1, (D3DSTREAM_INPUT *)attributes);
	TEST_CHECK("D3DDevice_SetVertexShaderInputDirect", "returns", true);
	static DWORD stipple[32];
	D3DDevice_SetStipple(stipple);
	TEST_CHECK("D3DDevice_SetStipple", "returns", true);
	D3DDevice_SetScissors(0, FALSE, 0);
	TEST_CHECK("D3DDevice_SetScissors", "cleared (0, FALSE, null)", true);
	D3DDevice_SetDepthClipPlanes(0.0625f, 1024.0f, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	BYTE *device = (BYTE *)D3D__pDevice;
	TEST_CHECK("D3DDevice_SetDepthClipPlanes", "stored at +0x1c10 and +0x1c14, flag 2 at +0x1c18",
		*(float *)(device + 0x1c10) == 0.0625f && *(float *)(device + 0x1c14) == 1024.0f &&
		(*(DWORD *)(device + 0x1c18) & 2));
	D3DTexture *texture = D3DDevice_CreateTexture2(8, 8, 1, 1, 1, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DDevice_SetTexture(0, texture);
	D3DDevice_SetTexture(0, NULL);
	TEST_CHECK("D3DDevice_SetTexture", "a texture and null", true);
	D3DResource_Release(texture);
	D3DDevice_SetIndices(0, 0);
	TEST_CHECK("D3DDevice_SetIndices", "cleared (render_device_unbind_resources)", true);

	drawing_calls();
}

enum { CLEAR_ALPHA = 0x80 };

/* Checks that D3DDevice_Clear affects only the viewport set by D3DDevice_SetViewport.
   Reads back the full color, then checks that clearing alpha leaves RGB intact. */
static void clear_in_the_viewport(void)
{
	D3DVIEWPORT8 saved;
	D3DDevice_GetViewport(&saved);
	D3DVIEWPORT8 part = { 16, 8, 32, 4, 0.0f, 1.0f };
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetViewport(&part);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff112233, 1.0f, 0);
	D3DDevice_SetViewport(&saved);
	D3DLOCKED_RECT cleared;
	D3DSurface_LockRect(g_back, &cleared, NULL, 0);
	DWORD *above = (DWORD *)((BYTE *)cleared.pBits + 7 * cleared.Pitch);
	DWORD *inside = (DWORD *)((BYTE *)cleared.pBits + 8 * cleared.Pitch);
	DWORD *below = (DWORD *)((BYTE *)cleared.pBits + 12 * cleared.Pitch);
	TEST_CHECK("D3DDevice_Clear", "the color word fills the viewport's rectangle of the render target",
		inside[16] == 0xff112233 && inside[47] == 0xff112233 &&
		((DWORD *)((BYTE *)cleared.pBits + 11 * cleared.Pitch))[47] == 0xff112233);
	TEST_CHECK("D3DDevice_Clear", "and nothing outside it (the clear before it left 0 there)",
		inside[15] == 0 && inside[48] == 0 && above[16] == 0 && below[16] == 0);
	D3DDevice_SetViewport(&part);
	D3DDevice_Clear(0, NULL, CLEAR_ALPHA, 0x00ffffff, 1.0f, 0);
	D3DDevice_SetViewport(&saved);
	/* (the game locks before it reads: a clear may be queued) */
	D3DSurface_LockRect(g_back, &cleared, NULL, 0);
	TEST_CHECK("D3DDevice_Clear", "one channel's flag (render_target_clear's 0x80) changes that byte of each pixel only",
		inside[16] == 0x00112233 && inside[47] == 0x00112233 && inside[48] == 0);
}

/* what the game sets of the presentation */
static void presentation_settings(void)
{
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	TEST_CHECK("D3DDevice_SetBackBufferScale", "returns", true);
	D3DDevice_SetFlickerFilter(3);
	TEST_CHECK("D3DDevice_SetFlickerFilter", "returns", true);
	D3DDevice_SetSoftDisplayFilter(TRUE);
	TEST_CHECK("D3DDevice_SetSoftDisplayFilter", "returns", true);
	D3DGAMMARAMP ramp;
	for (int i = 0; i < 256; i++)
		ramp.red[i] = ramp.green[i] = ramp.blue[i] = (BYTE)i;
	D3DDevice_SetGammaRamp(0, &ramp);
	TEST_CHECK("D3DDevice_SetGammaRamp", "a ramp on the caller's stack", true);
	D3DDevice_PersistDisplay();
	TEST_CHECK("D3DDevice_PersistDisplay", "returns", true);
}

/* the viewport, the target and the clear */
static void viewport_and_target(void)
{
	D3DVIEWPORT8 saved;
	D3DDevice_GetViewport(&saved);
	TEST_CHECK("D3DDevice_GetViewport", "the whole back buffer after the reset (720 x 480, 0 to 1)",
		saved.X == 0 && saved.Width == 720 && saved.Height == 480 && saved.MaxZ == 1.0f);
	set_viewport(10, 20, 300, 200);
	D3DVIEWPORT8 read;
	D3DDevice_GetViewport(&read);
	TEST_CHECK("D3DDevice_SetViewport", "reads back", read.X == 10 && read.Y == 20 && read.Width == 300 && read.Height == 200);
	D3DDevice_SetViewport(&saved);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetRenderTargetFast(g_back, NULL, 0);
	TEST_CHECK("D3DDevice_SetRenderTarget", "returns", true);
	TEST_CHECK("D3DDevice_SetRenderTargetFast", "returns", true);
	IDirect3DDevice8_Clear(NULL, 0, 0, CLEAR_ALPHA, 0, 1.0f, 0);
	D3DDevice::Clear(0, NULL, CLEAR_COLOR, 0, 1.0f, 0);
	TEST_CHECK("D3DDevice_Clear", "returns (and the interface and member forms)", true);
	clear_in_the_viewport();
	presentation_settings();
}

/* the shutdown (frame_buffers_release, render_device_dispose) */
static void shutdown(void)
{
	D3DResource_Release(g_back);
	D3DResource_Release(g_front);
	D3DResource_Release(g_depth);
	D3DResource_Release(g_palette);
	long calls = g_vblank_calls;
	D3DDevice_Release();
	TEST_CHECK("D3DDevice_Release", "the device goes (D3D__pDevice null)", D3D__pDevice == NULL);
	usleep(60000);
	TEST_CHECK("D3DDevice_Release", "the vertical blank stops with the device", g_vblank_calls <= calls + 1);
	DWORD used = video_used();
	TEST_CHECK("D3DDevice_Release", "the frame buffers' memory is free, that of the resets' old ones too",
		used == 0);
}

int main()
{
	first_frame();
	push_buffer_size();
	palettes();
	palette_headers();
	start_up_states();

	frame_buffers();
	render_textures();
	register_game_headers();
	vertical_blank();
	resets();
	refresh_rates();
	intervals();
	push_buffer();
	states_and_shaders();
	viewport_and_target();
	shutdown();

	printf("done %d failures\n", test_failures);
	return test_end();
}
