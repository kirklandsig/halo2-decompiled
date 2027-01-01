/* port/graphics/behind_test.cpp checks that the frame file and window get
   complete frames while software drawing is still queued. Start at main
   for the three passes. watch_tests.py runs them with one drawing thread.

   A lock before presentation can drain the queue and hide a missing wait.
   Each scene blends 40 full-screen quads to keep the thread busy.

   Pass 1 locks the front buffer after each present. The lock waits for
   every draw, so the checksum describes the complete scene.

   Pass 2 presents the same scenes without waiting for the draws. It prints
   the checksums from pass 1 and sleeps briefly between frames. A present
   can wait for the copy queued by the last one. The file writer accepts
   a copy only when idle, so this may take several frames.
   After the first present, a present taking at least 10 ms ends the pass.
   If none takes that long the test fails, even if the drawing thread
   simply kept up. watch_tests.py checks the saved
   frame against its checksum, using the first frame of pass 2 for the
   window and any frame of pass 2 for the file.

   Pass 3 checks port_resource_wait in graphics_resources.c. An unrelated
   texture lock and a vertex block's busy check should return promptly.
   Locking the last draw's texture must wait for that draw, so writing new
   pixels through the lock cannot change the draw's result. */

#include "test_scenes.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

enum
{
	WIDTH = 640, HEIGHT = 480,
	SCENES = 4,    /* of pass 1, each told apart from the others */
	QUADS = 40,    /* over the whole window, in each scene */
	MOST = 24,     /* frames of pass 2 */
	BETWEEN_FRAMES_US = 20000
};

static double const MIN_WAIT_MS = 10.0;

/* Send the built-in program a color and a position at a pixel center.
   set_colored_window_vertex uses the test program's pixel edges instead. */
static void vertex(float x, float y, DWORD color)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	send_position(D3DVSDE_VERTEX, x, y);
}

/* one scene: the window cleared, then quads over all of it, each blended
   over the ones before, so a frame short of its last draws differs from
   the whole one in nearly every pixel */
static void scene(DWORD number)
{
	DWORD seed = 20261222 + number * 7919;
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000 | (number * 0x203040), 1.0f, 0);
	for (int i = 0; i < QUADS; i++)
	{
		DWORD colors[4];
		for (int c = 0; c < 4; c++)
			colors[c] = 0x60000000 | next_24_bits(seed);
		D3DDevice_Begin(D3DPT_QUADLIST);
		vertex(0, 0, colors[0]);
		vertex(WIDTH, 0, colors[1]);
		vertex(WIDTH, HEIGHT, colors[2]);
		vertex(0, HEIGHT, colors[3]);
		D3DDevice_End();
	}
}

/* every texel of a 64 x 64 texture the same, through a lock; the
   milliseconds the lock took */
static double fill(D3DTexture *texture, DWORD color)
{
	D3DLOCKED_RECT locked;
	double began = now_ms(), took;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	took = now_ms() - began;
	for (int i = 0; i < 64 * 64; i++)
		((DWORD *)locked.pBits)[i] = color;
	D3DTexture_UnlockRect(texture, 0);
	return took;
}

/* a quad that shows a texture's first texel (the program scales the
   texture coordinates by 0: register 85), not blended */
static void textured_quad(D3DTexture *texture)
{
	static D3DPIXELSHADERDEF program;
	show_register(&program, 1, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, texture);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_Begin(D3DPT_QUADLIST);
	vertex(100, 100, 0xffffffff);
	vertex(200, 100, 0xffffffff);
	vertex(200, 200, 0xffffffff);
	vertex(100, 200, 0xffffffff);
	D3DDevice_End();
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetPixelShaderProgram(NULL);
}

/* Return a checksum of the presented frame, one byte at a time, skipping row padding.
   Locking the front buffer waits for all queued draws that touch it.
   Return zero if there is no front buffer. */
static DWORD shown_checksum(void)
{
	D3DSurface *front = NULL;
	D3DLOCKED_RECT locked;
	DWORD sum = PORT_HASH32;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return 0;
	D3DSurface_LockRect(front, &locked, NULL, 0);
	for (DWORD y = 0; y < HEIGHT; y++)
	{
		unsigned char const *row = (unsigned char const *)locked.pBits + y * locked.Pitch;
		for (DWORD x = 0; x < WIDTH * 4; x++)
			sum = checksum_step(sum, row[x]);
	}
	D3DSurface_UnlockRect(front);
	D3DResource_Release(front);
	return sum;
}

/* a frame's line, as the window's test reads it: what was presented, and its checksum */
static void frame_shown(DWORD sum)
{
	static unsigned long frame;
	printf("frame %lu %d %d %08lx\n", ++frame, WIDTH, HEIGHT, (unsigned long)sum);
}

/* pass 1: each frame read back, and its checksum kept */
static void read_pass(DWORD sums[SCENES])
{
	bool apart = true;
	for (int i = 0; i < SCENES; i++)
	{
		scene(i);
		D3DDevice_Swap(0);
		sums[i] = shown_checksum();
		frame_shown(sums[i]);
		for (int j = 0; j < i; j++)
			apart = apart && sums[j] != sums[i];
	}
	TEST_CHECK("behind", "the scenes differ from each other, so a frame of another's pixels is told apart", apart);
}

/* pass 2: the same scenes in turn, the last read back, each present at once
   after the draws. Stop at MOST or when a later present takes 10 ms or more. */
static void present_pass(DWORD const sums[SCENES])
{
	double last_ms = 0;
	int drawn = 0;
	while (drawn < MOST && (drawn < 2 || last_ms < MIN_WAIT_MS))
	{
		double began;
		if (drawn)
			usleep(BETWEEN_FRAMES_US);
		scene(drawn % SCENES);
		began = now_ms();
		D3DDevice_Swap(0);
		last_ms = now_ms() - began;
		frame_shown(sums[drawn % SCENES]);
		drawn++;
	}
	printf("behind %d present(s) of pass 2, the last %d ms\n", drawn, (int)last_ms);
	TEST_CHECK("behind", "a present of pass 2 waited (10 ms or more) for the copy queued at the one before, so the "
		"drawing thread was behind when that copy was handed on", last_ms >= MIN_WAIT_MS && drawn > 1);
	/* the device's memory, once every draw is drawn, holds the last scene:
	   pass 2 drew what pass 1 did */
	TEST_CHECK("behind", "the last frame of pass 2 is pass 1's, byte for byte",
		shown_checksum() == sums[(drawn - 1) % SCENES]);
}

/* Check that only the texture in use has to wait and that the queued draw saw its original color.
   Try up to eight times for a wait of at least 10 ms with the other calls taking under half as long.
   Check four pixels in column 150 of the textured quad, stopping at the first wrong color. */
static void lock_pass(D3DSurface *back)
{
	D3DTexture *read = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DTexture *other = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	bool wait_observed = false, pixels_preserved = read && other;
	double texture_wait_ms = 0, unrelated_ms = 0;
	/* the geometry cache's header of a block: kind 0, a count of 1 */
	D3DResource block = D3DResource();
	block.Common = 1;
	block.Data = port_video_physical(port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE));
	for (int turn = 0; turn < 8 && pixels_preserved && !wait_observed; turn++)
	{
		D3DLOCKED_RECT locked;
		DWORD first = 0xff204060 + turn;
		double began;
		fill(read, first);
		scene(0);
		textured_quad(read);
		unrelated_ms = fill(other, 0xff808080);
		began = now_ms();
		D3DResource_IsBusy(&block);
		unrelated_ms += now_ms() - began;
		texture_wait_ms = fill(read, 0xffffffff);
		wait_observed = texture_wait_ms >= MIN_WAIT_MS && unrelated_ms < texture_wait_ms / 2;
		D3DSurface_LockRect(back, &locked, NULL, 0);
		for (int y = 100; y < 200; y += 33)
		{
			DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
			pixels_preserved = pixels_preserved && ((row[150] ^ first) & 0xffffff) == 0;
		}
		D3DSurface_UnlockRect(back);
	}
	printf("locks behind: %d us for memory no queued draw reads, %d ms for the last draw's texture\n",
		(int)(unrelated_ms * 1000), (int)texture_wait_ms);
	TEST_CHECK("behind", "with draws queued, a lock of a texture none of them reads and a busy test of a vertex block "
		"come back at once, and a lock of the texture the last one reads waits for it", wait_observed);
	TEST_CHECK("behind", "the draw queued before the lock has the texture's pixels from before what was written after "
		"it", pixels_preserved);
	D3DResource_Release(read);
	D3DResource_Release(other);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	DWORD sums[SCENES];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL behind no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	load_and_select_program(game_program);
	set_window_registers(WIDTH, HEIGHT);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	read_pass(sums);
	present_pass(sums);
	lock_pass(back);
	D3DResource_Release(back);
	D3DResource_Release(depth);
	D3DDevice_Release();
	printf("done %d failures\n", test_failures);
	return test_end();
}
