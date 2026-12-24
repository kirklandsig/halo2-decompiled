/* port/graphics/behind_test.cpp: the frames handed on while the drawing
   threads are behind (round 370). On the headless device the frame for
   the frame file, and the one for the window, is copied in the software
   path's queue, and the next present hands the copy on once it is whole.
   The other tests draw small scenes and lock what they drew, so their
   queue is empty at every present and a hand-over that did not wait would
   go unseen. This test gives the queue a tenth of a second's work or more
   a frame (one drawing thread, test.py's setting) and presents again at
   once.

   Pass 1 draws each scene, presents it, and reads the presented frame
   back through a lock of the front buffer, which waits for every draw:
   the scenes' checksums. Pass 2 draws the same scenes with no lock and no
   other call that waits, so each present comes while the draws before it
   are still queued; its frames' lines carry pass 1's checksums. It ends
   at the first present that waited for the copy queued at the one before
   (a frame is copied for the file only while the file's writer is idle,
   which may take a few frames), and fails when none did: with a queue
   that kept up, or a hand-over that did not wait, there is none. test.py
   then compares the frame file left (any frame of pass 2) or the window's
   frame (pass 2's first) with that frame's line.

   Pass 3 is the waits for one resource's memory (graphics_resources.c's
   port_resource_wait, round 370), again with the queue behind: a lock of
   a texture no queued draw reads and a busy test of a vertex block come
   back while the draws are still queued; a lock of the texture the last
   queued draw reads waits for it, so what the test then writes there is
   not in that draw's pixels. */

#include "test.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
/* the host C library's clock: seconds and nanoseconds, 32 bits each */
struct host_time
{
	long seconds, nanoseconds;
};
extern "C" int __cdecl clock_gettime(int clock, host_time *out);

static double now_ms(void)
{
	host_time t;
	clock_gettime(1, &t);
	return t.seconds * 1000.0 + t.nanoseconds / 1000000.0;
}

enum
{
	WIDTH = 640, HEIGHT = 480,
	SCENES = 4,    /* of pass 1, each told apart from the others */
	QUADS = 40,    /* over the whole window, in each scene */
	MOST = 24      /* frames of pass 2 */
};

static D3DPRESENT_PARAMETERS present_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	unsigned char *bytes = (unsigned char *)&parameters;
	for (unsigned i = 0; i < sizeof(parameters); i++)
		bytes[i] = 0;
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = WIDTH;
	parameters.BackBufferHeight = HEIGHT;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* the built-in program and its window registers, as draw_test.cpp's */
static void use_game_program(void)
{
	float constants[48], rows[20];
	D3DDevice_LoadVertexShaderProgram(game_program, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	for (int i = 0; i < 48; i++)
		constants[i] = 0.0f;
	constants[40] = WIDTH * 0.5f;
	constants[41] = HEIGHT * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = WIDTH * 0.5f + 0.5f;
	constants[45] = HEIGHT * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
	for (int i = 0; i < 20; i++)
		rows[i] = (i % 5 == 0 && i < 16) ? 1.0f : 0.0f;
	D3DDevice_SetVertexShaderConstant(81, rows, 5);
}

static void vertex(float x, float y, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.0f) / 320.0f, (240.0f - y) / 240.0f, 0.5f, 1.0f);
}

/* one scene: the window cleared, then quads over all of it, each blended
   over the ones before, so a frame short of its last draws differs from
   the whole one in nearly every pixel */
static void scene(DWORD number)
{
	DWORD seed = 20261222 + number * 7919;
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000 | (number * 0x203040), 1.0f, 0);
	for (int i = 0; i < QUADS; i++)
	{
		DWORD colors[4];
		for (int c = 0; c < 4; c++)
		{
			seed = seed * 1664525u + 1013904223u;
			colors[c] = 0x60000000 | (seed >> 8);
		}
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
	program.PSTextureModes = 1;
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = 8;
	program.PSFinalCombinerInputsEFG = 0x1800;
	D3DDevice_SetPixelShaderProgram(&program);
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

/* the presented frame's bytes through a lock of the front buffer (every
   queued draw is drawn first) */
static DWORD shown_checksum(void)
{
	D3DSurface *front = NULL;
	D3DLOCKED_RECT locked;
	DWORD sum = 2166136261u;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return 0;
	D3DSurface_LockRect(front, &locked, NULL, 0);
	for (DWORD y = 0; y < HEIGHT; y++)
	{
		unsigned char const *row = (unsigned char const *)locked.pBits + y * locked.Pitch;
		for (DWORD x = 0; x < WIDTH * 4; x++)
			sum = (sum ^ row[x]) * 16777619u;
	}
	D3DSurface_UnlockRect(front);
	D3DResource_Release(front);
	return sum;
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	DWORD sums[SCENES], frame = 0;
	double longest = 0;
	bool apart = true;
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
	D3DVIEWPORT8 viewport = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DDevice_SetViewport(&viewport);
	use_game_program();
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 770);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 771);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
	/* pass 1: each frame read back */
	for (int i = 0; i < SCENES; i++)
	{
		scene(i);
		D3DDevice_Swap(0);
		sums[i] = shown_checksum();
		printf("frame %lu %d %d %08lx\n", (unsigned long)++frame, WIDTH, HEIGHT, (unsigned long)sums[i]);
		for (int j = 0; j < i; j++)
			apart = apart && sums[j] != sums[i];
	}
	TEST_CHECK("behind", "the scenes differ from each other, so a frame of another's pixels is told apart", apart);
	/* pass 2: the same scenes in turn, nothing read, each present at once
	   after the draws, until one waited (round 380, lane 2's finding: but
	   two at least, as on a busy host the first may wait already) */
	int drawn = 0;
	while (drawn < MOST && (drawn < 2 || longest < 10.0))
	{
		double began;
		if (drawn)
			usleep(20000);
		scene(drawn % SCENES);
		began = now_ms();
		D3DDevice_Swap(0);
		longest = now_ms() - began;
		printf("frame %lu %d %d %08lx\n", (unsigned long)++frame, WIDTH, HEIGHT, (unsigned long)sums[drawn % SCENES]);
		drawn++;
	}
	printf("behind %d present(s) of pass 2, the last %d ms\n", drawn, (int)longest);
	TEST_CHECK("behind", "a present of pass 2 waited (10 ms or more) for the copy queued at the one before, so the "
		"drawing thread was behind when that copy was handed on", longest >= 10.0 && drawn > 1);
	/* the device's memory, once every draw is drawn, holds the last scene:
	   pass 2 drew what pass 1 did */
	TEST_CHECK("behind", "the last frame of pass 2 is pass 1's, byte for byte",
		shown_checksum() == sums[(drawn - 1) % SCENES]);
	/* pass 3: one resource's memory */
	{
		D3DTexture *read = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		D3DTexture *other = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		bool left = false, kept = read && other;
		double own = 0, others = 0;
		/* the geometry cache's header of a block: kind 0, a count of 1 */
		D3DResource block = D3DResource();
		void *vertices = port_video_alloc(0x1000, 0x1000);
		block.Common = 1;
		block.Data = port_video_physical(vertices);
		for (int turn = 0; turn < 8 && kept && !left; turn++)
		{
			D3DLOCKED_RECT locked;
			DWORD first = 0xff204060 + turn;
			double began;
			fill(read, first);
			scene(0);
			textured_quad(read);
			others = fill(other, 0xff808080);
			began = now_ms();
			D3DResource_IsBusy(&block);
			others += now_ms() - began;
			own = fill(read, 0xffffffff);
			left = own >= 10.0 && others < own / 2;
			D3DSurface_LockRect(back, &locked, NULL, 0);
			for (int y = 100; y < 200; y += 33)
				kept = kept && ((((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[150] ^ first) & 0xffffff) == 0;
			D3DSurface_UnlockRect(back);
		}
		printf("locks behind: %d us for memory no queued draw reads, %d ms for the last draw's texture\n",
			(int)(others * 1000), (int)own);
		TEST_CHECK("behind", "with draws queued, a lock of a texture none of them reads and a busy test of a vertex block "
			"come back at once, and a lock of the texture the last one reads waits for it", left);
		TEST_CHECK("behind", "the draw queued before the lock has the texture's pixels from before what was written after "
			"it", kept);
		D3DResource_Release(read);
		D3DResource_Release(other);
	}
	D3DResource_Release(back);
	D3DResource_Release(depth);
	D3DDevice_Release();
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
