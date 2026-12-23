/* port/speed/host/even_test.c: the pixel stage's ways of round 262 for a
   draw whose reads are simple (graphics_pixel.c, graphics_raster.c), a host
   C test of port/speed/test.py's. It takes the pixel stage in whole, to
   turn its settings, and links with the raster stage; the things of other
   files they read are here.

   - A pass whose stages step a texel a pixel reads each texture straight
     from its row (port_wide8_even_begin).
   - A stage whose texture is one colour is a number (port_plan_alike_of).
   - A coordinate past 2^23 texels is read with the others of its span, not
     by itself (port_wide8_flat_level).

   Random draws of two kinds, each made twice on the same memory: first the
   way that takes four pixels at most, whose reads are each pixel's own, then
   the way the settings ask for. A pass is a rectangle on whole pixels; each
   of its one to four stages reads a texture (32-bit texels in rows, or in
   the swizzled order; greys; compressed blocks; some of one colour, some of
   one colour but for a texel or for a level) at a place a texel a pixel
   further, begun anywhere on a grid of 1/256 or off it, or a step that is
   not a texel. The other kind is a few triangles weighed through 1/w or
   not, whose coordinates may lie millions of texels away or be no numbers.
   Now and then a texture's bytes change between two draws, with the wait the
   device makes. Every pixel must have the same colour word both ways.

   Prints "even: <draws> draws, <passes> passes read by rows, <alike> with a
   stage of one colour, <far> with places past 2^23, <pixels> pixels written,
   <wrong> wrong". */

#include "../../graphics/graphics_pixel.c"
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
#define TEST_TEXTURES 28
#define TEST_ROOM (200u * 100u * 4u)
#define TEST_TRIANGLES 6

static DWORD test_target[TEST_WORDS], test_before[TEST_WORDS], test_first[TEST_WORDS];
static BYTE __attribute__((aligned(64))) test_bytes[TEST_TEXTURES][TEST_ROOM];
static struct port_sampler test_textures[TEST_TEXTURES];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static unsigned test_count;
static int test_far;   /* a corner's coordinate past 2^23 texels */

/* a texture's bytes: 0 random, 1 one colour, 2 one colour but for a byte, 3 one colour but for its last level */
static void test_fill(unsigned which, unsigned way)
{
	struct port_sampler const *s = &test_textures[which];
	struct port_sampler_level const *last = &s->mips[s->mip_levels - 1];
	unsigned step = s->bytes ? s->bytes : 16, i, past = last->offset + last->size;
	for (i = 0; i < past; i++)
		test_bytes[which][i] = way && i >= step ? test_bytes[which][i - step] : (BYTE)test_next(256);
	if (way == 2)
		test_bytes[which][test_next(past)] ^= 1u << test_next(8);
	else if (way == 3)
		for (i = last->offset; i < past; i++)
			test_bytes[which][i] ^= 0x10;
}

static void test_texture(unsigned which)
{
	static int const kinds[] = { PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888, PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888,
		PORT_TEXEL_Y8, PORT_TEXEL_DXT1, PORT_TEXEL_DXT5 };
	struct port_sampler *s = &test_textures[which];
	unsigned kind = which % 7, blocks = kind >= 5, level;
	DWORD width, height, offset = 0;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = kinds[kind];
	s->bits = test_bytes[which];
	s->linear = kind < 2;
	s->swizzled = !blocks && !s->linear;
	s->bytes = blocks ? 0 : s->kind == PORT_TEXEL_Y8 ? 1 : 4;
	width = s->linear ? 40 + test_next(160) : 4u << test_next(5);
	height = s->linear ? 20 + test_next(80) : 4u << test_next(5);
	s->width = width;
	s->height = height;
	s->depth = 1;
	s->levels = s->mip_levels = s->linear ? 1 : 1 + test_next(3);
	for (level = 0; level < s->mip_levels; level++)
	{
		struct port_sampler_level *m = &s->mips[level];
		m->offset = offset;
		m->width = width;
		m->height = height;
		m->depth = 1;
		m->pitch = blocks ? (width + 3) / 4 * (s->kind == PORT_TEXEL_DXT1 ? 8 : 16) : width * s->bytes;
		m->size = m->slice = m->pitch * (blocks ? (height + 3) / 4 : height);
		offset += m->size;
		width = width > 1 ? width / 2 : 1;
		height = height > 1 ? height / 2 : 1;
	}
	s->pitch = s->mips[0].pitch;
	s->size = s->slice = s->mips[0].size;
	test_fill(which, which < 14 ? 0 : 1 + which % 3);
}

/* a program that weighs the four texels, the first colour and constants into both the colour and the alpha */
static void test_program(void)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned i;
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = 0x11003;
	p->PSRGBInputs[0] = 0x08010902;
	p->PSAlphaInputs[0] = 0x18111912;
	p->PSRGBInputs[1] = 0x0a010b04;
	p->PSAlphaInputs[1] = 0x1a111b14;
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
	p->PSFinalCombinerInputsABCD = 0xc;
	p->PSFinalCombinerInputsEFG = 0x1c00;
}

static void test_draw(void)
{
	static DWORD const address[] = { 3, 3, 3, 1, 1, 1, 2, 4 };
	static float const taps[] = { 0.0f, 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -3.0f };
	unsigned stages = 1 + test_next(4), stage, k, i, part, pass = test_next(4) != 0, one = test_next(3) ? test_next(TEST_TEXTURES) : ~0u;
	int weighed = !pass && test_next(2);
	float x0 = 8.0f * (float)test_next(3), y0 = (float)test_next(9), x1 = TEST_WIDTH - (float)test_next(40), y1 = TEST_HEIGHT - (float)test_next(9);
	float from[4][2], step[4][2], w = 100.0f + 1000.0f * test_part();
	int straight = pass && test_next(4);   /* every stage a texel a pixel, on the grid */
	if (straight && test_next(2))
		x1 = x0 + (test_next(2) ? 128.0f : 144.0f);
	memset(&test_pixel, 0, sizeof(test_pixel));
	memset(test_triangles, 0, sizeof(test_triangles));
	test_far = 0;
	test_pixel.on = 1;
	test_pixel.program = 1;
	test_pixel.counts = &test_counts;
	test_program();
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
		*s = test_textures[one != ~0u && test_next(4) ? one : test_next(TEST_TEXTURES)];
		s->address_u = address[test_next(straight ? 6 : 8)];
		s->address_v = address[test_next(straight ? 6 : 8)];
		s->address_w = 1;
		s->border = test_next(0x10000) * 0x10001u;
		s->mag_filter = 1 + (test_next(4) != 0);
		s->min_filter = test_next(4) ? s->mag_filter : 3 - s->mag_filter;
		s->mip_reads = s->mip_levels > 1 && test_next(4);
		s->mip_filter = s->mip_reads ? 1 + test_next(2) : 0;
		s->lod_bias = test_next(3) ? 0.0f : 3.0f * test_part() - 0.5f;
		test_pixel.texture_modes[stage] = 1;
		/* where the first pixel reads, in texels, and how far on the next does */
		for (part = 0; part < 2; part++)
		{
			step[stage][part] = straight || test_next(2) ? 1.0f : 0.25f + 2.0f * test_part();
			from[stage][part] = (float)test_next(8) + (test_next(2) ? taps[test_next(8)] : straight || test_next(2) ?
				(float)test_next(512) / 256.0f : test_part());
			/* (just before a texel: some steps further on it rounds to it) */
			if (test_next(8) == 0)
				from[stage][part] = (float)(1 + test_next(3)) - (test_next(2) ? 0.5f : 0.0f) - 1.0f / 4194304.0f;
		}
	}
	test_count = pass ? 2 : TEST_TRIANGLES;
	for (k = 0; k < test_count; k++)
	{
		struct port_triangle *t = &test_triangles[k];
		float ox = TEST_WIDTH * test_part(), oy = TEST_HEIGHT * test_part(), size = 10.0f + 150.0f * test_part();
		for (i = 0; i < 3; i++)
		{
			int right = k ? i == 1 : i != 0, low = k ? i != 0 : i == 2;
			t->x[i] = pass ? right ? x1 : x0 : ox + size * (test_part() - 0.5f);
			t->y[i] = pass ? low ? y1 : y0 : oy + size * (test_part() - 0.5f);
			t->w[i] = weighed ? 100.0f + 1000.0f * test_part() : w;
			t->z[i] = 1000.0f;
			t->fog[i] = 1.0f;
			for (part = 0; part < 4; part++)
				t->color[i][part] = test_part();
			for (stage = 0; stage < stages; stage++)
			{
				struct port_sampler const *s = &test_pixel.samplers[stage];
				float *at = t->texture[i][stage], wide = s->linear ? 1.0f : (float)s->width, high = s->linear ? 1.0f : (float)s->height;
				if (pass)
				{
					at[0] = (from[stage][0] + step[stage][0] * (t->x[i] - x0)) / wide;
					at[1] = (from[stage][1] + step[stage][1] * (t->y[i] - y0)) / high;
				}
				else
				{
					at[0] = 100.0f * (test_part() - 0.3f) / wide;
					at[1] = 100.0f * (test_part() - 0.3f) / high;
				}
				at[3] = 1.0f;
			}
		}
	}
	if (!pass && test_next(3) == 0)
	{
		/* far away, at every corner or at one; or no number at one */
		static float const far[] = { 1.2e7f, 2.0e7f, -3.0e7f, 2.0e9f, 5.0e9f, -1.0e12f, 1.0e30f };
		unsigned at = test_next(4), part_of = test_next(2);
		float odd = test_next(3) ? far[test_next(7)] : test_next(2) ? __builtin_nanf("") : __builtin_inff();
		stage = test_next(stages);
		for (k = 0; k < test_count; k++)
			for (i = 0; i < 3; i++)
				if (at == 3 || at == i)
					test_triangles[k].texture[i][stage][part_of] = odd * (1.0f + test_part());
		test_far = 1;
	}
}

static unsigned long test_make(void)
{
	struct port_target target;
	unsigned long written;
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)test_target;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	written = port_raster(&target, test_triangles, test_count, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &test_pixel);
	port_raster_finish();
	return written;
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 2000, d, k, exact = (unsigned)port_wide_exact;
	unsigned long passes = 0, alike = 0, far = 0, wrong = 0, written = 0;
	/* argument 2: another row of random draws */
	for (k = 0; argc > 2 && k < 1000u * (unsigned)atoi(argv[2]); k++)
		test_next(2);
	for (k = 0; k < TEST_TEXTURES; k++)
		test_texture(k);
	for (d = 0; d < draws; d++)
	{
		unsigned long last = 0, bad = 0;
		struct port_pixel_plan const *plan = &port_plan;
		int rows = 0;
		if (test_next(20) == 0)
			test_fill(test_next(TEST_TEXTURES), test_next(4));
		port_pixel_kept_moved();
		test_draw();
		for (k = 0; k < TEST_WORDS; k++)
			test_target[k] = test_before[k] = (DWORD)(k * 2654435761u + d * 40503u);
		port_wide_exact = 0;   /* (no pixels side by side) */
		test_make();
		memcpy(test_first, test_target, sizeof(test_first));
		memcpy(test_target, test_before, sizeof(test_target));
		port_wide_exact = (int)exact;
#if PORT_WIDE_EIGHT
		for (k = 0; k < PORT_PLAN_BANDS; k++)
			port_wide_evens[k].row = -1;
#endif
		test_make();
#if PORT_WIDE_EIGHT
		for (k = 0; k < PORT_PLAN_BANDS; k++)
			rows |= port_wide_evens[k].row >= 0;
#endif
		for (k = 0; k < PORT_PLAN_POOL; k++)
			if (port_plan_pool[k].draws > last)
				last = (plan = &port_plan_pool[k])->draws;
		passes += rows;
		alike += plan->alike != 0;
		far += test_far;
		for (k = 0; k < TEST_WORDS; k++)
		{
			bad += test_target[k] != test_first[k];
			written += test_target[k] != test_before[k];
		}
		if (bad && wrong++ < 8)
			fprintf(stderr, "even: draw %u: %lu words of %u wrong (rows %d, one colour %x, far %d, %u triangles)\n", d, bad,
				TEST_WORDS, rows, plan->alike, test_far, test_count);
	}
	printf("even: %u draws, %lu passes read by rows, %lu with a stage of one colour, %lu with places past 2^23, %lu pixels written, "
		"%lu wrong\n", d, passes, alike, far, written, wrong);
	return wrong != 0;
}
