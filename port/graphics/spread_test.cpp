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

#include "test_scenes.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	FRAMES = 6,
	MEAN_FRAMES = 2,           /* the frames after the word "mean" */
	DRAWS = 60,                /* in a frame */
	SIDE = 128, LEVELS = 8     /* the textures: 128 x 128 texels down to one */
};

/* set_sampler_states uses this for both D3DTSS_MINFILTER and D3DTSS_MAGFILTER.
   D3DTSS_MAXANISOTROPY limits the number of reads along the slant. */
enum { ANISOTROPIC_FILTER = 3 };

/* Each anisotropic choice adds one read to the limit, starting at one.
   Point and linear filters ignore the random limit. */
enum
{
	POINT_CHOICE, LINEAR_CHOICE, FIRST_ANISOTROPIC,
	FILTER_CHOICES = FIRST_ANISOTROPIC + PORT_SPREAD_READS
};

/* Selects a pixel program that reads 2D textures and multiplies the RGB values of stages `one` and `two`.
   When the stages match it uses `one` alone. Alpha always comes from `one`. */
static void use_pixel_program(DWORD one, DWORD two)
{
	static D3DPIXELSHADERDEF program;
	memset(&program, 0, sizeof(program));
	program.PSTextureModes = pack_texture_modes(MODE_FLAT, MODE_FLAT, MODE_FLAT, MODE_FLAT);
	program.PSCombinerCount = FINAL_COMBINER_ONLY;
	DWORD const a = FIRST_TEXTURE_REGISTER + one, b = FIRST_TEXTURE_REGISTER + two;
	program.PSFinalCombinerInputsABCD = one == two ? a : combiner_inputs(a, b);
	program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | a) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

static D3DTexture *colors[PORT_TEXTURE_STAGES];      /* one for each stage */

/* Creates the textures and fills every texel with a random color. The last texture has only the base level. */
static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	for (int stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		int const levels = stage == PORT_TEXTURE_STAGES - 1 ? 1 : LEVELS;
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
	DWORD const one = next() % PORT_TEXTURE_STAGES, two = next() % 2 ? one : next() % PORT_TEXTURE_STAGES;
	bool const same_depth = next() % 3 == 0;
	texture_test_corner corners[4];
	float const x0 = between(0.0f, 520.0f), y0 = between(0.0f, 400.0f), x1 = x0 + between(30.0f, 260.0f),
		y1 = y0 + between(20.0f, 200.0f);
	float const w = between(100.0f, 2000.0f);
	/* the stages: the nearest texel, four weighed, or one to four reads at most; any level filter and address
	   modes; at times a level bias */
	for (DWORD stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD const filter_choice = next() % FILTER_CHOICES;
		DWORD const filter = filter_choice == POINT_CHOICE ? D3DTEXF_POINT :
			filter_choice == LINEAR_CHOICE ? D3DTEXF_LINEAR : ANISOTROPIC_FILTER;
		D3DDevice_SetTexture(stage, stage == one || stage == two ? colors[stage] : NULL);
		set_sampler_states(stage, filter,
			filter_choice < FIRST_ANISOTROPIC ? next() % (PORT_SPREAD_READS + 1) : filter_choice - FIRST_ANISOTROPIC + 1,
			next() % 3, 1 + next() % 4, 1 + next() % 4);
		if (next() % 4 == 0)
		{
			float const bias = between(-1.0f, 1.0f);
			D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&bias);
		}
	}
	use_pixel_program(one, two);
	for (int i = 0; i < 4; i++)
	{
		texture_test_corner &c = corners[i];
		c.x = (i == 1 || i == 2 ? x1 : x0) + between(-15.0f, 15.0f);
		c.y = (i < 2 ? y0 : y1) + between(-15.0f, 15.0f);
		/* a floor: near below, far above; or all of it as far away */
		c.w = same_depth ? w : i < 2 ? w * between(3.0f, 5.0f) : w * between(0.9f, 1.1f);
	}
	/* each stage's texture squeezed across and down, half of them turned too */
	for (int set = 0; set < PORT_TEXTURE_STAGES; set++)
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
	draw_textured_quad(corners);
}

/* t alone, on stage 0 */
static void set_only_texture(D3DTexture *t)
{
	for (int stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		D3DDevice_SetTexture(stage, stage ? NULL : t);
}

/* Draw a rectangle with texture coordinates from (0, top) to (right, bottom) for all four stages.
   Only stage 0 reads a texture. */
static inline __attribute__((always_inline)) void draw_sample_rectangle(float x, float y, float width, float height,
	float right, float top, float bottom)
{
	texture_test_corner corners[4];
	for (int i = 0; i < 4; i++)
	{
		texture_test_corner &c = corners[i];
		bool const far_x = i == 1 || i == 2;
		c.x = far_x ? x + width : x;
		c.y = i < 2 ? y : y + height;
		c.w = 1000.0f;
		for (int set = 0; set < PORT_TEXTURE_STAGES; set++)
		{
			c.sets[set][0] = far_x ? right : 0.0f;
			c.sets[set][1] = i < 2 ? top : bottom;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	draw_textured_quad(corners);
}

/* Checks each pixel of a strip against the mean of evenly spaced texture reads along its width.
   The horizontal scale falls just short of `times` texels per pixel to avoid a change in the read count.
   Stores the largest error in *worst and returns true if it is at most one gray step. */
static bool strip_is_mean_of_reads(D3DSurface *back, int times, int *worst)
{
	enum { ACROSS = 32, DOWN = 8, STRIP_WIDTH = 512, STRIP_HEIGHT = 16, LEFT = 100, TOP = 100 };
	D3DTexture *t = D3DDevice_CreateTexture2(STRIP_WIDTH, STRIP_HEIGHT, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	unsigned char greys[STRIP_WIDTH];
	int const count = times < PORT_SPREAD_READS ? times : PORT_SPREAD_READS;
	float const step = (float)times - 0.25f;           /* texels from one pixel to the next */
	*worst = 0;
	seed = 0x1234567u + times;
	D3DTexture_LockRect(t, 0, &locked, NULL, 0);
	for (int x = 0; x < STRIP_WIDTH; x++)
	{
		greys[x] = (unsigned char)(next() >> 8);
		for (int y = 0; y < STRIP_HEIGHT; y++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = 0xff000000u | greys[x] * 0x10101u;
	}
	D3DTexture_UnlockRect(t, 0);
	set_only_texture(t);
	set_sampler_states(0, ANISOTROPIC_FILTER, PORT_SPREAD_READS, D3DTEXF_NONE, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
	use_pixel_program(0, 0);
	/* a texel to a pixel down, `step` across: this format's coordinates are
	   counted in texels */
	draw_sample_rectangle(LEFT, TOP, ACROSS, DOWN, ACROSS * step, 4, DOWN + 4);
	/* Every pixel uses the same offsets from its center, in units of one pixel step. */
	double read_offsets[PORT_SPREAD_READS];
	for (int i = 1; i <= count; i++)
		read_offsets[i - 1] = (double)i / (count + 1) - 0.5;
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int y = 0; y < DOWN; y++)
		for (int x = 0; x < ACROSS; x++)
		{
			/* the reads' places, in texels, each weighed from the two columns it lies between */
			double const middle = (x + 0.5) * step;
			double sum = 0.0;
			for (int i = 0; i < count; i++)
			{
				double const at = middle + step * read_offsets[i] - 0.5;
				int low = at < 0.0 ? 0 : (int)at;
				double part = at < 0.0 ? 0.0 : at - low;
				int high = low < STRIP_WIDTH - 1 ? low + 1 : STRIP_WIDTH - 1;
				sum += greys[low] * (1.0 - part) + greys[high] * part;
			}
			int const wanted = (int)(sum / count + 0.5);
			int const got = ((unsigned char const *)locked.pBits)[(TOP + y) * locked.Pitch + 4 * (LEFT + x)];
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
	set_sampler_states(0, ANISOTROPIC_FILTER, PORT_SPREAD_READS, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
	use_pixel_program(0, 0);
	draw_sample_rectangle(200, 200, 64, 64, 64.0f * 12.0f / SIDE, 0, 64.0f / SIDE);
	int const grey = surface_word_at(back, 230, 230) & 0xff;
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
		if (!strip_is_mean_of_reads(back, times, &worst))
		{
			printf("note a texture %d times shorter one way: %d steps from the mean of its reads\n", times, worst);
			right = false;
		}
	TEST_CHECK("spread", "a texture one to sixteen times shorter one way: each pixel is the mean of as many reads as "
		"the slant asks for, four at most, laid evenly along the pixel's step", right);
	/* Four reads cover twelve texels. At three texels per read the mip level
	   is log2(3), between levels 1 and 2, so the expected grey is about 51. */
	static_assert(PORT_SPREAD_READS == 4, "The expected mip level assumes four reads across twelve texels");
	grey = read_level_grey(back);
	printf("note twelve times shorter one way: a grey of %d, 32 a level\n", grey);
	TEST_CHECK("spread", "the level the reads come from is that of the part each stands for",
		grey > 49 && grey < 53);
}

/* Runs the random draws and prints a checksum for each frame.
   The first character of the argument selects the run. An 'm' runs mean_of_reads first,
   then MEAN_FRAMES frames. A digit from 1 through 6 selects that many frames for drivers that
   take a long time to build the shaders. Otherwise the test draws FRAMES frames. */
int main(int argc, char **argv)
{
	char const word = argc > 1 ? argv[1][0] : 0;
	int const mean = word == 'm';
	int const frames = mean ? MEAN_FRAMES : word >= '1' && word <= '0' + FRAMES ? word - '0' : FRAMES;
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
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	load_own_program(textures_program, PORT_TEXTURE_STAGES);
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
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000, 1.0f, 0);
		seed = 0x9e3779b9u + frame * 6007u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(back, WIDTH, HEIGHT);
		printf("spread %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	print_draw_counts();
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
