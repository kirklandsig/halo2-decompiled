/* port/graphics/outside_test.cpp: check that skipping triangles outside the
   viewport leaves the colour and depth buffers unchanged. Draw each scene
   twice, with skipping enabled and disabled (port_outside_choose). Compare
   the buffer hashes and check that the first run skips both individual
   triangles and whole draws.

   The scenes exercise viewport edges, small w and vertices behind the eye,
   with no depth test and with depth tested on z or w. Each pixel that passes
   adds one to the low colour byte so overlapping triangles leave a count.

   Start at main. It runs scene for the triangles, then test_meshes for the
   vertices. That one draws indexed meshes twice and compares the buffers in the
   same way. In the first run each vertex gets its color together with its place.
   The second run enables port_stream_parts_choose so the device can compute
   positions first and skip colors for vertices it no longer needs.
   During Vulkan comparison both runs use whole vertices.

   test.py runs this on the software and Vulkan paths. The Vulkan check also
   draws the full triangle list in memory and compares each presented frame. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	LEFT = 200, TOP = 150, ACROSS = 120, DOWN = 90,   /* the viewport */
	DRAWS = 96,
	MOST = 24,                                        /* triangles of a draw */
	MESHES = 12, SIDE = 13,                           /* meshes of a scene, and the vertices along a mesh's side */
	SQUARES = (SIDE - 1) * (SIDE - 1)                 /* each two triangles */
};
/* an edge of the viewport that all of a draw's places lie past */
enum { NO_SIDE = -1, LEFT_SIDE, RIGHT_SIDE, UPPER_SIDE, LOWER_SIDE };

/* Return a random window coordinate on one axis. low and size are the viewport's
   start and length on that axis. One of four cases is chosen at random: near the
   start, near the end, inside, or anywhere from 150 pixels before the viewport
   to 150 pixels after it. */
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

/* Clear the whole window, then set the scenes' smaller viewport and the program that takes places in the window. */
static void begin_scene(void)
{
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0, 1.0f, 0);
	set_viewport(LEFT, TOP, ACROSS, DOWN);
	load_own_program(NULL, 0);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
}

/* Draw the scene's triangles. The same number gives the same ones. */
static void scene(DWORD number)
{
	seed = 0x9e3779b9u + number * 7919u;
	begin_scene();
	for (int d = 0; d < DRAWS; d++)
	{
		int const count = 1 + (int)(next() % MOST), side = d % 4 < 2 ? (int)(next() % 4) : NO_SIDE;
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int i = 0; i < count; i++)
		{
			float x[3], y[3], w[3];
			for (int c = 0; c < 3; c++)
			{
				x[c] = place(LEFT, ACROSS);
				y[c] = place(TOP, DOWN);
				w[c] = next() % 12 ? between(100.0f, 4000.0f) : between(-300.0f, 20.0f);
				/* In two draws out of four, all vertices lie beyond one edge.
				   In the second, each triangle has one vertex behind the eye.
				   Clipping at the eye or near plane can bring it into view.
				   The z test here clips at the eye and the depth range. */
				if (side >= 0)
					w[c] = d % 4 && c == 0 ? between(-4000.0f, -100.0f) : between(100.0f, 4000.0f);
				if (side == LEFT_SIDE)
					x[c] = LEFT - between(1.1f, 90.0f);
				else if (side == RIGHT_SIDE)
					x[c] = LEFT + ACROSS + between(1.1f, 90.0f);
				else if (side == UPPER_SIDE)
					y[c] = TOP - between(1.1f, 90.0f);
				else if (side == LOWER_SIDE)
					y[c] = TOP + DOWN + between(1.1f, 90.0f);
			}
			for (int c = 0; c < 3; c++)
				set_colored_window_vertex(x[c], y[c], between(0.05f, 0.95f) * w[c], w[c], 1 | (next() & 0x010100));
		}
		D3DDevice_End();
	}
}

struct mesh_vertex { float place[4]; DWORD color; };

/* the vertices of a mesh: a sheet over the viewport and beyond it, crumpled, so that some of its triangles turn away. A
   few vertices lie behind the eye */
static void crumple(mesh_vertex *vertices)
{
	for (int i = 0; i < SIDE * SIDE; i++)
	{
		float const w = next() % 40 ? between(100.0f, 4000.0f) : between(-300.0f, 20.0f);
		float const x = LEFT + ACROSS * (0.2f * (float)(i % SIDE) - 0.7f) + between(-14.0f, 14.0f);
		float const y = TOP + DOWN * (0.2f * (float)(i / SIDE) - 0.7f) + between(-14.0f, 14.0f);
		place_in_window(vertices[i].place, x, y, between(0.05f, 0.95f) * w, w);
		vertices[i].color = 0xff000000 | next();
	}
}

/* Draws MESHES crumpled meshes through indices, each from its own part of VERTICES. The same number gives the same meshes.
   It also chooses the cull mode. */
static void meshes(DWORD number, mesh_vertex *vertices)
{
	static DWORD const culls[3] = { 0, D3DCULL_CW, D3DCULL_CCW };
	static port_attribute_entry attributes[16];
	static D3DResource header;
	static DWORD stream[3] = { (DWORD)&header, sizeof(mesh_vertex), 0 };
	static WORD order[6 * SQUARES];
	seed = 0x51ed270bu + number * 104729u;
	for (int i = 0; i < SQUARES; i++)
	{
		WORD const first = (WORD)(i / (SIDE - 1) * SIDE + i % (SIDE - 1));
		WORD const square[6] = { first, (WORD)(first + 1), (WORD)(first + SIDE + 1), first, (WORD)(first + SIDE + 1),
			(WORD)(first + SIDE) };
		memcpy(order + 6 * i, square, sizeof(square));
	}
	attributes[0].format = ATTRIBUTE_FLOAT4;
	attributes[TEST_COLOR_INPUT].format = ATTRIBUTE_PACKED_COLOR;
	attributes[TEST_COLOR_INPUT].offset = offsetof(mesh_vertex, color);
	header.Common = 1;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, culls[number % 3]);
	D3DDevice_SetIndices(NULL, 0);
	for (int i = 0; i < MESHES; i++, vertices += SIDE * SIDE)
	{
		crumple(vertices);
		header.Data = port_video_physical(vertices);
		D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)attributes, 1, (D3DSTREAM_INPUT *)stream);
		D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 6 * SQUARES, order);
	}
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
}

/* Return a hash of all surface words. The first pixel lies outside the
   viewport, so *drawn counts words that differ from the clear value.
   If requested, *most is the largest low byte. On the colour surface it counts the
   most contributions to one pixel, up to saturation at 255. */
static inline __attribute__((always_inline)) DWORD checksum(D3DSurface *surface, int *drawn, DWORD *most)
{
	int changed = 0;
	DWORD largest = 0;
	D3DLOCKED_RECT locked;
	DWORD sum = PORT_HASH32;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
	{
		DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
		for (int x = 0; x < WIDTH; x++)
		{
			sum = checksum_step(sum, row[x]);
			changed += row[x] != *(DWORD const *)locked.pBits;
			if (most && (row[x] & 0xff) > largest)
				largest = row[x] & 0xff;
		}
	}
	*drawn = changed;
	if (most)
		*most = largest;
	D3DSurface_UnlockRect(surface);
	return sum;
}

/* Draw the meshes twice with the same depth setting and check that the pictures match.
   The first run uses whole vertices. The second must skip some vertex colors unless
   Vulkan comparison is on. In that case both runs must use whole vertices. */
static void test_meshes(int z, D3DSurface *depth, char const *setting)
{
	static mesh_vertex *const vertices = (mesh_vertex *)port_video_alloc(MESHES * SIDE * SIDE * sizeof(mesh_vertex),
		PORT_VIDEO_PAGE);
	DWORD sums[2][2];
	int drawn = 0, depths;
	/* [0] the vertices that began with x, y, z and w alone, and [1] those of them that were finished */
	unsigned long before[2], whole[2], in_parts[2];
	D3DDevice_SetRenderState(D3DRS_ZENABLE, z);
	port_stream_parts_counts(before);
	for (int parts = 0; parts < 2; parts++)
	{
		D3DSurface *back = NULL;
		int const kept = port_stream_parts_choose(parts);
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		begin_scene();
		meshes((DWORD)z, vertices);
		sums[parts][0] = checksum(back, &drawn, NULL);
		sums[parts][1] = checksum(depth, &depths, NULL);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
		port_stream_parts_choose(kept);
		port_stream_parts_counts(parts ? in_parts : whole);
	}
	unsigned long const begun = in_parts[0] - whole[0], finished = in_parts[1] - whole[1];
	printf("mesh %d: %lu vertices in two parts, %lu of them with the second; %d pixels drawn; %08lx %08lx\n", z,
		begun, finished, drawn, (unsigned long)sums[1][0], (unsigned long)sums[1][1]);
	TEST_CHECK("outside", setting, sums[0][0] == sums[1][0] && sums[0][1] == sums[1][1] && drawn > ACROSS * DOWN / 2);
	/* With the backend's check on, every triangle is written out from whole vertices. No vertex comes in two parts then. */
	TEST_CHECK("outside", "a mesh's vertices that no triangle left names stay without a color, and none with the switch at 0",
		whole[0] == before[0] && (port_vulkan_checking() ? begun == 0 :
			begun == MESHES * SIDE * SIDE && finished < begun * 3 / 4));
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	static char const *const settings[3] = { "no depth test", "the depth test on z", "the depth test on w" };
	static char const *const mesh_settings[3] = { "a mesh with no depth test", "a mesh with the depth test on z",
		"a mesh with the depth test on w" };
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
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	for (int z = 0; z < 3; z++)
	{
		DWORD sums[2][2], most = 0;
		int drawn[2][2];   /* pixels and depths that are not the clear's */
		D3DDevice_SetRenderState(D3DRS_ZENABLE, z);
		port_outside_counts_of(before);
		for (int way = 0; way < 2; way++)
		{
			int const kept = port_outside_choose(!way);
			D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
			D3DDevice_SetRenderTarget(back, depth);
			scene(z);
			sums[way][0] = checksum(back, &drawn[way][0], &most);
			sums[way][1] = checksum(depth, &drawn[way][1], NULL);
			D3DDevice_Swap(0);
			D3DResource_Release(back);
			port_outside_choose(kept);
			port_outside_counts_of(way ? after : first);
		}
		printf("outside %d: %lu triangles left out, %lu draws; %d pixels and %d depths drawn, a pixel %lu times at most; "
			"%08lx %08lx\n", z, first[0] - before[0], first[1] - before[1], drawn[0][0], drawn[0][1],
			(unsigned long)most, (unsigned long)sums[0][0],
			(unsigned long)sums[0][1]);
		TEST_CHECK("outside", settings[z], sums[0][0] == sums[1][0] && sums[0][1] == sums[1][1] &&
			most < 255 && drawn[0][0] > ACROSS * DOWN / 2 && (!z || drawn[0][1] > ACROSS * DOWN / 2));
		TEST_CHECK("outside", "triangles and whole draws were left out, and none with the switch at 0",
			first[0] - before[0] > 100 && first[1] - before[1] >= DRAWS / 4 && after[0] == first[0] && after[1] == first[1]);
	}
	for (int z = 0; z < 3; z++)
		test_meshes(z, depth, mesh_settings[z]);
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
