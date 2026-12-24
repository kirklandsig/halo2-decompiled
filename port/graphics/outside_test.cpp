/* port/graphics/outside_test.cpp: the triangles left out because they lie
   outside the draw's rectangle (graphics_target.c's port_target_inside,
   round 370). Random triangles in and around a small viewport (many with
   a corner or a side within 2.5 pixels of its edge, some far outside,
   some with a corner behind the eye or a small w), in draws of 1 to 24,
   some of them wholly outside, are drawn added up in steps of one (so
   each triangle stays in the sum) and with each of the three depth
   settings (none, z, w); then the same draws again with every
   triangle drawn, as before round 370 (port_outside_choose). The two
   pictures and the two depth buffers must be the same, byte for byte, and
   the first way must have left triangles and whole draws out. test.py
   runs it on the headless device, on the Vulkan backend and there with
   the backend's check, where the memory's twin of each draw is made with
   every triangle and each presented frame compared. */

#include "test.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	LEFT = 200, TOP = 150, ACROSS = 120, DOWN = 90,   /* the viewport */
	DRAWS = 96,
	MOST = 24                                         /* triangles of a draw */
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

/* a vertex program that ends as the game's programs do, with the w each
   corner is given (pixel_test.cpp's own_program_tail: 16 words, four
   instructions): v9 to the colour output (3); the place (v0) into
   temporary 12; its x, y and z times constant 10 (render_view_set_constants's scale,
   register -86) with the reciprocal of its w paired (so in temporary 1);
   then times temporary 1's w plus constant 11 (the centre, register -85)
   into the position, the last instruction */
static void own_program_tail(DWORD *words)
{
	/* v9 to the colour output (3) */
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	/* v0 to temporary 12, the position */
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	/* the position's x, y and z times constant 10 (the scale); with it
	   the reciprocal of temporary 12's w (into temporary 1) */
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	/* the position times temporary 1's w, plus constant 11 (the centre);
	   the last */
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
}

static void use_own_program(void)
{
	static DWORD own[1 + 4 * 4];
	float constants[48];
	own[0] = 4u << 16;
	own_program_tail(own + 1);
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	for (int i = 0; i < 48; i++)
		constants[i] = 0.0f;
	constants[40] = WIDTH * 0.5f;
	constants[41] = HEIGHT * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = WIDTH * 0.5f + 0.5f;
	constants[45] = HEIGHT * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

static DWORD seed;

static DWORD next(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

static float between(float low, float high)
{
	return low + (high - low) * (float)(next() & 0xffff) / 65535.0f;
}

/* a corner at a window place, with its w */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, z * w, w);
}

/* a place along one side's direction: near an edge of the viewport, in it
   or anywhere around it */
static float place(float low, float size)
{
	switch (next() % 4)
	{
	case 0: return low + between(-2.5f, 2.5f);
	case 1: return low + size + between(-2.5f, 2.5f);
	case 2: return low + between(0.0f, size);
	default: return low + between(-150.0f, size + 150.0f);
	}
}

/* the scene: its draws' triangles are the same for the same number */
static void scene(DWORD number)
{
	seed = 0x9e3779b9u + number * 7919u;
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, part = { LEFT, TOP, ACROSS, DOWN, 0.0f, 1.0f };
	D3DDevice_SetViewport(&whole);
	D3DDevice_Clear(0, NULL, 0xf3, 0, 1.0f, 0);
	D3DDevice_SetViewport(&part);
	use_own_program();
	for (int d = 0; d < DRAWS; d++)
	{
		int const count = 1 + (int)(next() % MOST), side = d % 4 < 2 ? (int)(next() % 4) : -1;
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int i = 0; i < count; i++)
		{
			float x[3], y[3], w[3];
			for (int c = 0; c < 3; c++)
			{
				x[c] = place(LEFT, ACROSS);
				y[c] = place(TOP, DOWN);
				w[c] = next() % 12 ? between(100.0f, 4000.0f) : between(-300.0f, 20.0f);
				/* one draw in four wholly past one side; one more with
				   all its places past one side and a corner of each
				   triangle behind the eye: cut at the eye it reaches
				   into the viewport, on z it is drawn at its places */
				if (side >= 0)
					w[c] = d % 4 && c == 0 ? between(-4000.0f, -100.0f) : between(100.0f, 4000.0f);
				if (side == 0)
					x[c] = LEFT - between(1.1f, 90.0f);
				else if (side == 1)
					x[c] = LEFT + ACROSS + between(1.1f, 90.0f);
				else if (side == 2)
					y[c] = TOP - between(1.1f, 90.0f);
				else if (side == 3)
					y[c] = TOP + DOWN + between(1.1f, 90.0f);
			}
			for (int c = 0; c < 3; c++)
				vertex(x[c], y[c], between(0.05f, 0.95f), w[c], 1 | (next() & 0x010100));
		}
		D3DDevice_End();
	}
}

static DWORD checksum(D3DSurface *surface, int *drawn, DWORD *most)
{
	int changed = 0;
	DWORD largest = 0;
	D3DLOCKED_RECT locked;
	DWORD sum = 2166136261u;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
	{
		DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
		for (int x = 0; x < WIDTH; x++)
		{
			sum = (sum ^ row[x]) * 16777619u;
			changed += row[x] != *(DWORD const *)locked.pBits;
			if ((row[x] & 0xff) > largest)
				largest = row[x] & 0xff;
		}
	}
	*drawn = changed;
	*most = largest;
	D3DSurface_UnlockRect(surface);
	return sum;
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	static char const *const settings[3] = { "no depth test", "the depth test on z", "the depth test on w" };
	unsigned long before[2], first[2], after[2];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL outside no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
	for (int z = 0; z < 3; z++)
	{
		DWORD sums[2][2], most = 0, unread;
		int drawn[2][2];   /* pixels and depths that are not the clear's (the first pixel's: outside the viewport) */
		D3DDevice_SetRenderState(D3DRS_ZENABLE, z);
		port_outside_counts_of(before);
		for (int way = 0; way < 2; way++)
		{
			int const kept = port_outside_choose(!way);
			D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
			D3DDevice_SetRenderTarget(back, depth);
			scene(z);
			sums[way][0] = checksum(back, &drawn[way][0], &most);
			sums[way][1] = checksum(depth, &drawn[way][1], &unread);
			D3DDevice_Swap(0);
			D3DResource_Release(back);
			port_outside_choose(kept);
			port_outside_counts_of(way ? after : first);
		}
		printf("outside %d: %lu triangles left out, %lu draws; %d pixels and %d depths drawn, a pixel %lu times at most; %08lx %08lx\n", z,
			first[0] - before[0], first[1] - before[1], drawn[0][0], drawn[0][1], (unsigned long)most, (unsigned long)sums[0][0],
			(unsigned long)sums[0][1]);
		TEST_CHECK("outside", settings[z], sums[0][0] == sums[1][0] && sums[0][1] == sums[1][1] &&
			most < 255 && drawn[0][0] > ACROSS * DOWN / 2 && (!z || drawn[0][1] > ACROSS * DOWN / 2));
		TEST_CHECK("outside", "triangles and whole draws were left out, and none with the switch at 0",
			first[0] - before[0] > 100 && first[1] - before[1] >= DRAWS / 4 && after[0] == first[0] && after[1] == first[1]);
	}
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
