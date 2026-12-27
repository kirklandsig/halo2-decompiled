/* port/graphics/spread_test.cpp: textures seen at a slant, read several
   times along it (the anisotropic filter: graphics_pixel.c's
   port_spread_of, graphics_shader_texture.c's port_shader_sample_spread).

   Random quads represent floors and walls. Their corners share one w or
   have different depths. Each draw uses one texture or multiplies two,
   varying the filters, address modes, mip levels and limit on reads.
   picture_tests.py compares Vulkan with the software path, including
   runs with one read per texture per pixel (HALO2_PORT_PIXEL_SPREAD=0). Switching
   to one read must change either every software frame or none of them.

   Start at main for the order of the tests and random_draw for the
   floors and walls. With "mean", main calls mean_of_reads before the
   random draws. Its first check computes the expected gray of each pixel
   from evenly spaced reads across a strip. Its second check gives each
   mip level a different gray so the result reveals which levels the
   filter samples. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	FRAMES = 6,
	FEW = 2,                   /* the frames after the word "mean" */
	DRAWS = 60,                /* in a frame */
	MOST = 4,                  /* the reads a pixel gets at most */
	SIDE = 128, LEVELS = 8     /* the textures: 128 x 128 texels down to one */
};

/* D3DTSS_MINFILTER's value for several reads along the slant (D3DTSS_MAXANISOTROPY: how many at most) */
#define FILTER_SEVERAL 3

#define VERTEX_COLOR 0xff0055aau      /* no draw here shows it */

/* Selects a pixel program that reads 2D textures and multiplies the RGB values of stages `one` and `two`.
   When the stages match it uses `one` alone. Alpha always comes from `one`. */
static void use_pixel_program(DWORD one, DWORD two)
{
	static D3DPIXELSHADERDEF program;
	memset(&program, 0, sizeof(program));
	for (DWORD stage = 0; stage < 4; stage++)
		program.PSTextureModes |= 1u << (5 * stage);
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = one == two ? 8 + one : (8 + one) << 24 | (8 + two) << 16;
	program.PSFinalCombinerInputsEFG = (0x18 + one) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* Sets one texture stage's filters and address modes. With FILTER_SEVERAL,
   most limits the number of reads per pixel. Resets the level bias, maximum
   mip level, color sign and alpha kill to zero. */
static void sampler_states(DWORD stage, DWORD filter, DWORD most, DWORD mip, DWORD address_u, DWORD address_v)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address_u);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address_v);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, mip);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, most);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* a corner at a window place with its w and its four texture coordinates */
struct corner_of { float x, y, w, sets[4][4]; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, VERTEX_COLOR);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (c.x - 320.5f) * c.w / 320.0f, (c.y - 240.5f) * c.w / -240.0f, 0.0f,
		c.w);
}

static void quad(corner_of const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		corner(corners[i]);
	D3DDevice_End();
}

static D3DTexture *colors[4];      /* one for each stage */

/* Creates the textures and fills every texel with a random color. The last texture has only the base level. */
static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	for (int stage = 0; stage < 4; stage++)
	{
		int const levels = stage == 3 ? 1 : LEVELS;
		D3DTexture *t = colors[stage] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, levels, 0, D3DFMT_A8R8G8B8,
			D3DRTYPE_TEXTURE);
		for (int level = 0; level < levels; level++)
		{
			DWORD const side = SIDE >> level;
			D3DTexture_LockRect(t, level, &locked, NULL, 0);
			for (DWORD y = 0; y < side; y++)
				for (DWORD x = 0; x < side; x++)
					((DWORD *)locked.pBits)[swizzled(x, y, side, side)] = next();
			D3DTexture_UnlockRect(t, level);
		}
	}
}

/* a rectangle with its corners moved a little, one stage's texture or the product of two on it */
static void random_draw(void)
{
	DWORD const one = next() % 4, two = next() % 2 ? one : next() % 4;
	bool const same_depth = next() % 3 == 0;
	corner_of corners[4];
	float const x0 = between(0.0f, 520.0f), y0 = between(0.0f, 400.0f), x1 = x0 + between(30.0f, 260.0f),
		y1 = y0 + between(20.0f, 200.0f);
	float const w = between(100.0f, 2000.0f);
	/* the stages: the nearest texel, four weighed, or one to four reads at most; any level filter and address
	   modes; at times a level bias */
	for (DWORD stage = 0; stage < 4; stage++)
	{
		DWORD const kind = next() % 6;
		D3DDevice_SetTexture(stage, stage == one || stage == two ? colors[stage] : NULL);
		sampler_states(stage, kind == 0 ? D3DTEXF_POINT : kind == 1 ? D3DTEXF_LINEAR : FILTER_SEVERAL,
			kind < 2 ? next() % 5 : kind - 1, next() % 3, 1 + next() % 4, 1 + next() % 4);
		if (next() % 4 == 0)
		{
			float const bias = between(-1.0f, 1.0f);
			D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&bias);
		}
	}
	use_pixel_program(one, two);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = (i == 1 || i == 2 ? x1 : x0) + between(-15.0f, 15.0f);
		c.y = (i < 2 ? y0 : y1) + between(-15.0f, 15.0f);
		/* a floor: near below, far above; or all of it as far away */
		c.w = same_depth ? w : i < 2 ? w * between(3.0f, 5.0f) : w * between(0.9f, 1.1f);
	}
	/* each stage's texture squeezed across and down, half of them turned too */
	for (int set = 0; set < 4; set++)
	{
		float const across = between(0.2f, 6.0f), down = between(0.2f, 6.0f);
		float const turned = next() % 2 ? between(-3.0f, 3.0f) : 0.0f;
		for (int i = 0; i < 4; i++)
		{
			float const u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i < 2 ? 1.0f : 0.0f;
			corners[i].sets[set][0] = u * across + v * turned;
			corners[i].sets[set][1] = v * down - u * turned;
			corners[i].sets[set][2] = 0.0f;
			corners[i].sets[set][3] = 1.0f;
		}
	}
	quad(corners);
}

/* t alone, on stage 0 */
static void set_only_texture(D3DTexture *t)
{
	for (int stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, stage ? NULL : t);
}

/* Draw a rectangle with all four stages reading from (0, top) to (right, bottom). */
static inline __attribute__((always_inline)) void draw_sample_rectangle(float x, float y, float width, float height,
	float right, float top, float bottom)
{
	corner_of corners[4];
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		bool const far_x = i == 1 || i == 2;
		c.x = far_x ? x + width : x;
		c.y = i < 2 ? y : y + height;
		c.w = 1000.0f;
		for (int set = 0; set < 4; set++)
		{
			c.sets[set][0] = far_x ? right : 0.0f;
			c.sets[set][1] = i < 2 ? top : bottom;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	quad(corners);
}

/* Checks each pixel of a strip against the mean of evenly spaced texture reads along its width.
   The horizontal scale falls just short of `times` texels per pixel to avoid a change in the read count.
   Stores the largest error in *worst and returns true if it is at most one gray step. */
static bool strip_right(D3DSurface *back, int times, int *worst)
{
	enum { ACROSS = 32, DOWN = 8 };
	D3DTexture *t = D3DDevice_CreateTexture2(512, 16, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	unsigned char greys[512];
	int const count = times < MOST ? times : MOST;     /* the reads */
	float const step = (float)times - 0.25f;           /* texels from one pixel to the next */
	*worst = 0;
	seed = 0x1234567u + times;
	D3DTexture_LockRect(t, 0, &locked, NULL, 0);
	for (int x = 0; x < 512; x++)
	{
		greys[x] = (unsigned char)(next() >> 8);
		for (int y = 0; y < 16; y++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = 0xff000000u | greys[x] * 0x10101u;
	}
	D3DTexture_UnlockRect(t, 0);
	set_only_texture(t);
	sampler_states(0, FILTER_SEVERAL, MOST, D3DTEXF_NONE, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
	use_pixel_program(0, 0);
	/* a texel to a pixel down, `step` across: this format's coordinates are
	   counted in texels */
	draw_sample_rectangle(100, 100, ACROSS, DOWN, ACROSS * step, 4, DOWN + 4);
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int y = 0; y < DOWN; y++)
		for (int x = 0; x < ACROSS; x++)
		{
			/* the reads' places, in texels, each weighed from the two columns it lies between */
			double const middle = (x + 0.5) * step;
			double sum = 0.0;
			for (int i = 1; i <= count; i++)
			{
				double at = middle + step * (count > 1 ? (double)i / (count + 1) - 0.5 : 0.0) - 0.5;
				int low = at < 0.0 ? 0 : (int)at;
				double part = at < 0.0 ? 0.0 : at - low;
				int high = low < 511 ? low + 1 : 511;
				sum += greys[low] * (1.0 - part) + greys[high] * part;
			}
			int const wanted = (int)(sum / count + 0.5);
			int const got = ((unsigned char const *)locked.pBits)[(100 + y) * locked.Pitch + 4 * (100 + x)];
			int const apart = got > wanted ? got - wanted : wanted - got;
			if (apart > *worst)
				*worst = apart;
		}
	D3DSurface_UnlockRect(back);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(t);
	return *worst <= 1;
}

/* Draw at twelve texels per pixel across and one down. Return the grey
   at an interior pixel, with 32 grey steps per mip level. */
static int read_level_grey(D3DSurface *back)
{
	D3DTexture *t = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	for (int level = 0; level < LEVELS; level++)
	{
		D3DTexture_LockRect(t, level, &locked, NULL, 0);
		for (int i = 0; i < (SIDE >> level) * (SIDE >> level); i++)
			((DWORD *)locked.pBits)[i] = 0xff000000u | (DWORD)(level * 32) * 0x10101u;
		D3DTexture_UnlockRect(t, level);
	}
	set_only_texture(t);
	sampler_states(0, FILTER_SEVERAL, MOST, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
	use_pixel_program(0, 0);
	draw_sample_rectangle(200, 200, 64, 64, 64.0f * 12.0f / SIDE, 0, 64.0f / SIDE);
	D3DSurface_LockRect(back, &locked, NULL, 0);
	int const grey = ((unsigned char const *)locked.pBits)[230 * locked.Pitch + 4 * 230];
	D3DSurface_UnlockRect(back);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(t);
	return grey;
}

/* Checks that the anisotropic filter averages evenly spaced reads and chooses the mip level for the area
   each read covers. Runs when the program gets the word "mean". */
static void mean_of_reads(D3DSurface *back)
{
	bool right = true;
	int worst, grey;
	for (int times = 1; times <= 16; times++)
		if (!strip_right(back, times, &worst))
		{
			printf("note a texture %d times shorter one way: %d steps from the mean of its reads\n", times, worst);
			right = false;
		}
	TEST_CHECK("spread", "a texture one to sixteen times shorter one way: each pixel is the mean of as many reads as "
		"the slant asks for, four at most, laid evenly along the pixel's step", right);
	/* Four reads cover twelve texels. At three texels per read the mip level
	   is log2(3), between levels 1 and 2, so the expected grey is about 51. */
	grey = read_level_grey(back);
	printf("note twelve times shorter one way: a grey of %d, 32 a level\n", grey);
	TEST_CHECK("spread", "the level the reads come from is that of the part each stands for",
		grey > 49 && grey < 53);
}

/* what the check compared, and which path drew, for test.py */
static void print_counts(void)
{
	unsigned long counts[8], drawn[PORT_VULKAN_PIXEL_COUNTS];
	port_backend_counts(counts);
	port_vulkan_pixel_counts(drawn);
	unsigned long const shader = drawn[PORT_VKP_SHADER], texture = drawn[PORT_VKP_TEXTURE];
	unsigned long const depth = drawn[PORT_VKP_DEPTH], other = drawn[PORT_VKP_OTHER];
	printf("frames checked %lu, different %lu, draws on the backend %lu, left to the software path %lu "
		"(%lu %lu %lu %lu)\n",
		counts[6], counts[7], drawn[PORT_VKP_DRAWN], shader + texture + depth + other, shader, texture, depth, other);
}

/* Runs the random draws and prints a checksum for each frame.
   The first character of the argument selects the run. An 'm' runs mean_of_reads first,
   then FEW frames. A digit from 1 through 6 selects that many frames for drivers that
   take a long time to build the shaders. Otherwise the test draws FRAMES frames. */
int main(int argc, char **argv)
{
	char const word = argc > 1 ? argv[1][0] : 0;
	int const mean = word == 'm';
	int const frames = mean ? FEW : word >= '1' && word <= '0' + FRAMES ? word - '0' : FRAMES;
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL spread no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	fill_textures();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	load_own_program(textures_program, 4);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	if (mean)
		mean_of_reads(back);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	for (int frame = 0; frame < frames; frame++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		seed = 0x9e3779b9u + frame * 6007u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(back, WIDTH, HEIGHT);
		printf("spread %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	print_counts();
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
