/* port/speed/host/kill_test.c: draws that leave a pixel out where a texel's
   alpha is 0, eight or four pixels at a time (graphics_pixel.c,
   port_plan_kill_of; graphics_raster.c), a host C test of
   port/speed/test.py's. It takes the pixel stage in whole, to turn its
   settings, and links with the raster stage; the things of other files they
   read are here.

   Random draws, each made twice on the same memory: a pixel at a time
   (port_pixel_shade), then as the settings ask. A draw is a few triangles
   weighed through 1/w or not, of one to four stages that read textures of
   every kind with an alpha and two without (words and half words in rows or
   in the swizzled order, greys, a palette, compressed blocks; much of each
   with an alpha of 0, some of one colour), one or more of which leave the
   pixel out; with borders, several levels, a coordinate that is no number
   now and then, programs that read a texel's alpha and that do not, an
   alpha test, a blend, a depth test and the stencil. Colour, depth and
   the counts must be the same.

   Prints "kill: <draws> draws, <plans> side by side, <pixels> pixels
   shaded, <wrong> wrong". Argument 2: another row of draws; 3: a fault put in
   on purpose (1 a stage forgotten, 2 a stage more). */

#include "../../graphics/graphics_pixel.c"
#include "../../runtime/host_memory.h"
#include <sys/mman.h>

/* the other files' parts */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
struct port_graphics_state port_graphics;
struct port_target_counts port_target_counts;
unsigned long port_memory_epoch = 1;
void port_raster_finish(void);

unsigned long port_visibility_serial(void)
{
	return 0;
}

void port_graphics_note(char const *text)
{
	(void)text;
}

int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 0;
}

void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	void *memory = mmap(NULL, length, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	(void)name;
	return memory == MAP_FAILED ? NULL : memory;
}

int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	(void)address;
	return 0;
}

void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name)
{
	(void)length;
	(void)name;
	return NULL;
}

int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run)
{
	(void)at;
	(void)length;
	(void)run;
	return -1;
}

void *port_video_pointer(DWORD physical)
{
	(void)physical;
	return NULL;
}

int port_format_bits(DWORD format)
{
	(void)format;
	return 32;
}

int port_format_linear(DWORD format)
{
	(void)format;
	return 0;
}

int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	(void)container;
	(void)face;
	(void)level;
	(void)out;
	return 0;
}

struct port_resource *port_resource_lookup(void const *header)
{
	(void)header;
	return NULL;
}

static unsigned long long test_state = 88172645463325252ull;

static unsigned test_next(unsigned n)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 20) % n;
}

static float test_part(void)
{
	return (float)test_next(1u << 20) / (float)(1u << 20);
}

#define TEST_WIDTH 160
#define TEST_HEIGHT 48
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_TEXTURES 39
#define TEST_KINDS 13
#define TEST_ROOM (70u * 1024u)
#define TEST_TRIANGLES 6

static DWORD test_target[TEST_WORDS], test_before[TEST_WORDS], test_first[TEST_WORDS];
static DWORD test_depth[TEST_WORDS], test_depth_before[TEST_WORDS], test_depth_first[TEST_WORDS];
static BYTE __attribute__((aligned(64))) test_bytes[TEST_TEXTURES][TEST_ROOM];
static DWORD test_palettes[TEST_TEXTURES][256];
static struct port_sampler test_textures[TEST_TEXTURES];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;

static void test_texture(unsigned which)
{
	static int const kinds[TEST_KINDS] = { PORT_TEXEL_ARGB8888, PORT_TEXEL_ARGB8888, PORT_TEXEL_ARGB4444, PORT_TEXEL_ARGB1555,
		PORT_TEXEL_AY8, PORT_TEXEL_A8, PORT_TEXEL_A8Y8, PORT_TEXEL_P8, PORT_TEXEL_DXT1, PORT_TEXEL_DXT3, PORT_TEXEL_DXT5,
		PORT_TEXEL_XRGB8888, PORT_TEXEL_Y8 };
	static unsigned const bytes[TEST_KINDS] = { 4, 4, 2, 2, 1, 1, 2, 1, 0, 0, 0, 4, 1 };
	struct port_sampler *s = &test_textures[which];
	unsigned kind = which % TEST_KINDS, blocks = !bytes[kind], unit = blocks ? kinds[kind] == PORT_TEXEL_DXT1 ? 8 : 16 : bytes[kind];
	unsigned level, i, way = test_next(5);
	DWORD width, height, offset = 0;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = kinds[kind];
	s->bits = test_bytes[which];
	s->palette = test_palettes[which];
	s->linear = kind == 0;
	s->swizzled = !blocks && !s->linear;
	s->bytes = blocks ? 0 : unit;
	s->width = width = s->linear ? 40 + test_next(100) : 4u << test_next(5);
	s->height = height = s->linear ? 20 + test_next(60) : 4u << test_next(5);
	s->depth = 1;
	s->levels = s->mip_levels = s->linear ? 1 : 1 + test_next(3);
	for (level = 0; level < s->mip_levels; level++)
	{
		struct port_sampler_level *m = &s->mips[level];
		m->offset = offset;
		m->width = width;
		m->height = height;
		m->depth = 1;
		m->pitch = blocks ? (width + 3) / 4 * unit : width * unit;
		m->size = m->slice = m->pitch * (blocks ? (height + 3) / 4 : height);
		offset += m->size;
		width = width > 1 ? width / 2 : 1;
		height = height > 1 ? height / 2 : 1;
	}
	s->pitch = s->mips[0].pitch;
	s->size = s->slice = s->mips[0].size;
	for (i = 0; i < 256; i++)
		test_palettes[which][i] = (test_next(65536) << 16 | test_next(65536)) & (test_next(2) ? 0xffffffffu : 0x00ffffffu);
	/* a texel or a block at a time: random, or random with an alpha of 0, or
	   all bytes 0; or the whole texture one of them */
	for (i = 0; i + unit <= offset; i += unit)
	{
		BYTE *to = &test_bytes[which][i];
		unsigned part, like = test_next(3);
		if (way == 0 && i)
		{
			memcpy(to, test_bytes[which], unit);
			continue;
		}
		for (part = 0; part < unit; part++)
			to[part] = like == 2 ? 0 : (BYTE)test_next(256);
		if (like == 1 && kinds[kind] == PORT_TEXEL_ARGB8888)
			to[3] = 0;
		else if (like == 1 && unit == 2)
			to[1] &= kinds[kind] == PORT_TEXEL_ARGB1555 ? 0x7f : kinds[kind] == PORT_TEXEL_A8Y8 ? 0 : 0x0f;
		else if (like == 1 && kinds[kind] == PORT_TEXEL_DXT1)
		{
			/* the second colour the larger: the last index is an alpha of 0 */
			to[1] &= 0x7f;
			to[3] |= 0x80;
			to[4 + test_next(4)] = 0xff;
		}
		else if (like == 1 && unit == 16)
			memset(to, 0, 8);
	}
}

/* 0: weighs the texels, the first colour and constants into the colour and
   the alpha; 1: no texel's alpha; 2: the first texel's colour alone, an
   alpha of 1; 3: the second colour and the texels' alphas */
static void test_program(unsigned way)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned i;
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = 0x11003;
	p->PSRGBInputs[0] = 0x08010902;
	p->PSAlphaInputs[0] = way == 1 ? 0x14111512 : 0x18111912;
	p->PSRGBInputs[1] = 0x0a010b04;
	p->PSAlphaInputs[1] = way == 1 ? 0x14111514 : 0x1a111b14;
	p->PSRGBInputs[2] = 0x0c200d20;
	p->PSAlphaInputs[2] = 0x1c301d30;
	p->PSRGBOutputs[0] = p->PSAlphaOutputs[0] = 0xc00;
	p->PSRGBOutputs[1] = p->PSAlphaOutputs[1] = 0xd00;
	p->PSRGBOutputs[2] = p->PSAlphaOutputs[2] = 0xc00;
	for (i = 0; i < 3; i++)
	{
		p->PSConstant0[i] = test_next(65536) << 16 | test_next(65536);
		p->PSConstant1[i] = test_next(65536) << 16 | test_next(65536);
	}
	p->PSFinalCombinerInputsABCD = way == 2 ? 0x8 : 0xc;
	p->PSFinalCombinerInputsEFG = way == 2 ? 0x3000 : 0x1c00;
	if (way == 2)
		p->PSCombinerCount = 0x11001;
	if (way == 3)
	{
		p->PSRGBInputs[0] = 0x05011902;
		p->PSAlphaInputs[0] = 0x15111812;
	}
}

static void test_draw(void)
{
	static DWORD const address[] = { 1, 1, 1, 3, 3, 2, 4, 4 };
	unsigned stages = 1 + test_next(4), stage, k, i, part, weighed = test_next(2);
	memset(&test_pixel, 0, sizeof(test_pixel));
	memset(test_triangles, 0, sizeof(test_triangles));
	test_pixel.on = test_pixel.program = 1;
	test_pixel.counts = &test_counts;
	test_program(test_next(4));
	if (test_next(3) == 0)
	{
		test_pixel.alpha_test = 1;
		test_pixel.alpha_function = 0x200 + test_next(8);
		test_pixel.alpha_reference = test_next(256);
	}
	test_pixel.depth_bits = (BYTE *)test_depth;
	test_pixel.depth_pitch = TEST_WIDTH * 4;
	test_pixel.depth_width = TEST_WIDTH;
	test_pixel.depth_height = TEST_HEIGHT;
	if (test_next(3))
	{
		test_pixel.depth = 2;
		test_pixel.depth_function = 0x201 + test_next(7);
		test_pixel.writes_depth = test_next(3) != 0;
		test_pixel.depth_near = 10.0f;
		test_pixel.depth_near_test = 10.0f - 10.0f / 1024.0f;
		test_pixel.depth_far = 16777215.0f;
	}
	if (test_next(5) == 0)
	{
		test_pixel.stencil = 1;
		test_pixel.stencil_function = 0x200 + test_next(8);
		test_pixel.stencil_reference = test_next(4);
		test_pixel.stencil_mask = 3;
		test_pixel.stencil_write_mask = 0xff;
		test_pixel.stencil_fail = test_pixel.stencil_depth_fail = D3DSTENCILOP_KEEP;
		test_pixel.stencil_pass = test_next(2) ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_KEEP;
	}
	if (test_next(3) == 0)
	{
		test_pixel.blend = 1;
		test_pixel.source_factor = 0x302;
		test_pixel.destination_factor = 0x303;
		test_pixel.operation = 0x8006;
	}
	for (stage = 0; stage < stages; stage++)
	{
		struct port_sampler *s = &test_pixel.samplers[stage];
		*s = test_textures[test_next(TEST_TEXTURES)];
		s->address_u = address[test_next(8)];
		s->address_v = address[test_next(8)];
		s->address_w = 1;
		s->border = test_next(2) ? test_next(0x10000) : test_next(0x10000) * 0x10001u;
		s->mag_filter = 1 + test_next(2);
		s->min_filter = test_next(4) ? s->mag_filter : 3 - s->mag_filter;
		s->mip_reads = s->mip_levels > 1 && test_next(4);
		s->mip_filter = s->mip_reads ? 1 + test_next(2) : 0;
		s->lod_bias = test_next(3) ? 0.0f : 3.0f * test_part() - 0.5f;
		test_pixel.texture_modes[stage] = 1;
		if (test_next(2))
			test_pixel.kill |= 1u << stage;
	}
	if (!test_pixel.kill)
		test_pixel.kill = 1u << test_next(stages);
	for (k = 0; k < TEST_TRIANGLES; k++)
	{
		struct port_triangle *t = &test_triangles[k];
		float ox = TEST_WIDTH * test_part(), oy = TEST_HEIGHT * test_part(), size = 10.0f + 150.0f * test_part();
		float w = 100.0f + 1000.0f * test_part(), reach = test_next(2) ? 10.0f : 100.0f;
		for (i = 0; i < 3; i++)
		{
			t->x[i] = ox + size * (test_part() - 0.5f);
			t->y[i] = oy + size * (test_part() - 0.5f);
			t->w[i] = weighed ? 100.0f + 1000.0f * test_part() : w;
			t->z[i] = 1000.0f;
			t->fog[i] = 1.0f;
			for (part = 0; part < 4; part++)
			{
				t->color[i][part] = test_part();
				t->specular[i][part] = test_part();
			}
			for (stage = 0; stage < stages; stage++)
			{
				struct port_sampler const *s = &test_pixel.samplers[stage];
				t->texture[i][stage][0] = reach * (test_part() - 0.3f) / (s->linear ? 1.0f : (float)s->width);
				t->texture[i][stage][1] = reach * (test_part() - 0.3f) / (s->linear ? 1.0f : (float)s->height);
				t->texture[i][stage][3] = 1.0f;
			}
		}
	}
	if (test_next(12) == 0)
		test_triangles[test_next(TEST_TRIANGLES)].texture[test_next(3)][test_next(stages)][test_next(2)] =
			test_next(2) ? __builtin_nanf("") : 1.0e30f;
}

/* the bands' registers hold no numbers when a draw begins: a part that its
   way reads and nothing filled shows in the picture */
static void test_registers(void)
{
	unsigned band, k;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		float *eight = (float *)(void *)port_wide_registers[band].s, *four = (float *)(void *)port_plan_bands[band].s;
		for (k = 0; k < sizeof(port_wide_registers[band].s) / sizeof(float); k++)
			eight[k] = __builtin_nanf("");
		for (k = 0; k < sizeof(port_plan_bands[band].s) / sizeof(float); k++)
			four[k] = __builtin_nanf("");
	}
}

static void test_make(void)
{
	struct port_target target;
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)test_target;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	test_registers();
	port_raster(&target, test_triangles, TEST_TRIANGLES, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &test_pixel);
	port_raster_finish();
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 2000, fault = argc > 3 ? (unsigned)atoi(argv[3]) : 0, d, k;
	unsigned long plans = 0, wrong = 0;
	unsigned long long shaded = 0;
	port_pixel_plan_mode();
	for (k = 0; argc > 2 && k < 1000u * (unsigned)atoi(argv[2]); k++)
		test_next(2);
	for (k = 0; k < TEST_TEXTURES; k++)
		test_texture(k);
	for (d = 0; d < draws; d++)
	{
		struct port_pixel_counts first;
		unsigned long planned;
		unsigned const kill = (test_draw(), test_pixel.kill);
		int same;
		if (d % 64 == 63)
		{
			/* (the draws before are finished; the device tells of the change) */
			test_texture(test_next(TEST_TEXTURES));
			port_memory_epoch++;
		}
		for (k = 0; k < TEST_WORDS; k++)
		{
			test_before[k] = (k + d) * 2654435761u;
			test_depth_before[k] = (test_next(2) ? 0xffffffu : 400u) << 8 | (k & 3);
		}
		port_pixel_kill_value = 0;
		memset(&test_counts, 0, sizeof(test_counts));
		memcpy(test_target, test_before, sizeof(test_target));
		memcpy(test_depth, test_depth_before, sizeof(test_depth));
		test_make();
		first = test_counts;
		memcpy(test_first, test_target, sizeof(test_first));
		memcpy(test_depth_first, test_depth, sizeof(test_depth_first));
		port_pixel_kill_value = -1;
		if (fault == 1 && (kill & (kill - 1)))
			test_pixel.kill = kill & (kill - 1);
		else if (fault == 2 && test_pixel.samplers[1].on)
			test_pixel.kill |= 3;
		planned = port_plan_draws_all;
		memset(&test_counts, 0, sizeof(test_counts));
		memcpy(test_target, test_before, sizeof(test_target));
		memcpy(test_depth, test_depth_before, sizeof(test_depth));
		test_make();
		plans += port_plan_draws_all != planned;
		shaded += test_counts.shaded;
		same = !memcmp(test_first, test_target, sizeof(test_first)) &&
			!memcmp(test_depth_first, test_depth, sizeof(test_depth_first)) && first.shaded == test_counts.shaded &&
			first.alpha_tested_out == test_counts.alpha_tested_out && first.blended == test_counts.blended;
		if (!same && wrong++ < 5)
			fprintf(stderr, "kill: draw %u differs: %lu and %lu shaded, kill %x, kinds %d %d %d %d\n", d,
				first.shaded, test_counts.shaded, kill, test_pixel.samplers[0].kind, test_pixel.samplers[1].kind,
				test_pixel.samplers[2].kind, test_pixel.samplers[3].kind);
	}
	printf("kill: %u draws, %lu side by side, %llu pixels shaded, %lu wrong\n", draws, plans, shaded, wrong);
	return wrong != 0;
}
