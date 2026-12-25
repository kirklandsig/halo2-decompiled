/* port/speed/host/even_test.c: the pixel stage's shorter ways for a draw
   whose reads are simple (graphics_pixel.c, graphics_raster.c), a host C test
   of port/speed/test.py's. It takes the pixel stage in whole, to turn its
   settings, and links with the raster stage; the things of other files they
   read are here.

   - A pass whose stages step a texel a pixel reads each texture straight from
     its row (port_wide8_even_begin).
   - A pass that steps another power of two, from an eighth of a texel to
     eight, weighs each row of a texture along itself once (port_even_fill).
   - So does a pass that steps anything else, or begins off the grid of 1/256
     of a texel: its places are the longer way's, a column and a row at a time
     (port_even_give).
   - A pass that moves a picture's place by a texel of another (modes 17 and
     9) reads its other pictures by rows (port_even_moved).
   - A stage whose texture is one colour is a number (port_plan_alike_of).
   - A coordinate past 2^23 texels is read with the others of its span, not by
     itself (port_wide8_flat_level).

   Random draws of two kinds, each made twice on the same memory: first the
   way that takes four pixels at most, whose reads are each pixel's own, then
   the way the settings ask for. A pass is a rectangle on whole pixels; each
   of its one to four stages reads a texture (32-bit texels in rows, or in the
   swizzled order; greys; compressed blocks; some of one colour, some of one
   colour but for a texel or for a level) at a place a texel a pixel or
   another power of two further, begun anywhere on a grid of 1/256 or off it,
   or any other step. The other kind is a few triangles weighed through 1/w or
   not, whose coordinates may lie millions of texels away or be no numbers.
   One draw in four has a depth test, over a buffer that hides blocks of it,
   and may write the depth. Half of the passes have a moved read: random
   mappings, coordinates that are the same all over or change along the pass,
   and now and then one that is no number, so its groups go the longer way.
   Now and then a texture's bytes change between two draws, with the wait the
   device makes; and now and then the draw before is made again over new
   bytes, as the game makes its glow in every frame, or over the same ones a
   little to the side. Every pixel must have the same colour word both ways.

   Prints "even: <draws> draws, <passes> passes read by rows, <scaled> of them
   larger or smaller, <given> of them off the grid, <moved> with a moved read,
   <alike> with a stage of one colour, <far> with places past 2^23, <pixels>
   pixels written, <wrong> wrong". */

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
#define TEST_TEXTURES 28
#define TEST_ROOM (200u * 100u * 4u)
#define TEST_TRIANGLES 6

static DWORD test_target[TEST_WORDS], test_before[TEST_WORDS], test_first[TEST_WORDS];
static DWORD test_depth[TEST_WORDS], test_depth_before[TEST_WORDS], test_depth_first[TEST_WORDS];
static BYTE __attribute__((aligned(64))) test_bytes[TEST_TEXTURES][TEST_ROOM];
static struct port_sampler test_textures[TEST_TEXTURES];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static unsigned test_count;
static int test_glow;  /* the draw to make is a low pass, a quarter of a texel a pixel, from 32-bit rows */
static int test_far;   /* a corner's coordinate past 2^23 texels */
static int test_moved; /* stage 2's place comes from a texel of stage 0's */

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

/* the draw just made with a moved read: stage 1 of mode 17 and stage 2 of
   mode 9, both on stage 0's texel, with their own coordinates */
static void test_move(void)
{
	static float const none[] = { 1.0e9f, -3.0e12f };
	unsigned stage, part, k, i, odd = test_next(8) == 0, at = 1 + test_next(2), of = test_next(3);
	struct port_sampler *s = &test_pixel.samplers[2];
	test_pixel.texture_modes[0] = 1;
	test_pixel.texture_modes[1] = 17;
	test_pixel.texture_modes[2] = 9;
	test_pixel.samplers[1].on = test_next(2);
	if (!s->on || test_next(2))
		*s = test_textures[test_next(TEST_TEXTURES)];
	s->address_u = s->address_v = 1 + 2 * test_next(2);
	s->address_w = 1;
	if (test_next(4))
	{
		s->mag_filter = s->min_filter = 2;
		s->mip_reads = 0;
		s->mip_filter = 0;
	}
	for (stage = 1; stage < 3; stage++)
	{
		float unit = !s->linear ? 1.0f : stage == 1 ? (float)s->width : (float)s->height;
		test_pixel.input_textures[stage] = 0;
		test_pixel.dot_mappings[stage] = stage == 2 && test_next(4) ? test_pixel.dot_mappings[1] : test_next(6);
		for (part = 0; part < 3; part++)
		{
			float base = unit * (2.0f * test_part() - 1.0f), along = test_next(2) ? unit * 0.02f * test_part() : 0.0f,
				down = test_next(2) ? unit * 0.02f * test_part() : 0.0f;
			for (k = 0; k < test_count; k++)
				for (i = 0; i < 3; i++)
					test_triangles[k].texture[i][stage][part] = odd && stage == at && part == of ?
						test_next(3) ? none[test_next(2)] : __builtin_nanf("") :
						base + along * test_triangles[k].x[i] + down * test_triangles[k].y[i];
		}
	}
	test_moved = 1;
}

static void test_draw(void)
{
	static DWORD const address[] = { 3, 3, 3, 1, 1, 1, 2, 4 };
	static float const taps[] = { 0.0f, 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -3.0f };
	static float const steps[] = { 0.25f, 0.25f, 0.5f, 4.0f, 0.125f, 2.0f, 8.0f, 1.0f };
	int scaled = test_next(2);   /* the steps of an even pass: any of those (else one) */
	float both = steps[test_next(8)];
	unsigned stages = 1 + test_next(4), stage, k, i, part, pass = test_next(4) != 0, one = test_next(3) ? test_next(TEST_TEXTURES) : ~0u;
	int weighed = !pass && test_next(2);
	float x0 = 8.0f * (float)test_next(3), y0 = (float)test_next(9), x1 = TEST_WIDTH - (float)test_next(40), y1 = TEST_HEIGHT - (float)test_next(9);
	float from[4][2], step[4][2], w = 100.0f + 1000.0f * test_part();
	int straight = pass && test_next(4);   /* every stage a texel a pixel, on the grid */
	if (straight && test_next(2))
		x1 = x0 + (test_next(2) ? 128.0f : 144.0f);
	/* (a low pass made again reads the rows it read last) */
	if (test_glow)
	{
		pass = straight = scaled = 1;
		weighed = 0;
		both = 0.25f;
		one = 7 * test_next(2);
		x0 = y0 = 0.0f;
		x1 = 144.0f;
	}
	if (test_glow || (straight && scaled && test_next(2)))
		y1 = y0 + 4.0f + (float)test_next(12);
	memset(&test_pixel, 0, sizeof(test_pixel));
	memset(test_triangles, 0, sizeof(test_triangles));
	test_far = test_moved = 0;
	test_pixel.on = 1;
	test_pixel.program = 1;
	test_pixel.counts = &test_counts;
	test_program();
	if (test_next(4) == 0)
	{
		test_pixel.depth = 2;
		test_pixel.depth_function = 0x201 + test_next(7);
		test_pixel.writes_depth = test_next(2);
		test_pixel.depth_near = 10.0f;
		test_pixel.depth_near_test = 10.0f - 10.0f / 1024.0f;
		test_pixel.depth_far = 16777215.0f;
		test_pixel.depth_bits = (BYTE *)test_depth;
		test_pixel.depth_pitch = TEST_WIDTH * 4;
		test_pixel.depth_width = TEST_WIDTH;
		test_pixel.depth_height = TEST_HEIGHT;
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
		*s = test_textures[one != ~0u && (test_glow || test_next(4)) ? one : test_next(TEST_TEXTURES)];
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
			step[stage][part] = straight && scaled ? test_glow || test_next(8) ? both : steps[test_next(8)] :
				straight || test_next(2) ? 1.0f : 0.25f + 2.0f * test_part();
			from[stage][part] = (float)test_next(8) + (test_next(2) ? taps[test_next(8)] : straight || test_next(2) ?
				(float)test_next(512) / 256.0f : test_part());
			/* (just before a texel: some steps further on it rounds to it) */
			if (!test_glow && test_next(8) == 0)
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
	if (pass && !test_glow && test_next(2))
		test_move();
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
	test_registers();
	written = port_raster(&target, test_triangles, test_count, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &test_pixel);
	port_raster_finish();
	return written;
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 2000, d, k, exact = (unsigned)port_wide_exact;
	unsigned long passes = 0, scaled = 0, given = 0, moved = 0, alike = 0, far = 0, wrong = 0, written = 0;
	/* argument 2: another row of random draws */
	for (k = 0; argc > 2 && k < 1000u * (unsigned)atoi(argv[2]); k++)
		test_next(2);
	for (k = 0; k < TEST_TEXTURES; k++)
		test_texture(k);
	for (d = 0; d < draws; d++)
	{
		unsigned long last = 0, bad = 0;
		struct port_pixel_plan const *plan = &port_plan;
		int rows = 0, other = 0, move = 0, off = 0;
		if (test_next(20) == 0)
			test_fill(test_next(TEST_TEXTURES), test_next(4));
		test_glow = d % 16 == 0;
		if (d && !test_glow && test_pixel.samplers[0].linear && (d % 16 < 6 || test_next(2) == 0))
		{
			unsigned aside = test_next(4) == 0, i;   /* (or the same bytes, a little to the side) */
			for (k = 0; k < test_count && aside; k++)
				for (i = 0; i < 3; i++)
					test_triangles[k].texture[i][0][0] += 1.5f;
			for (k = 0; k < TEST_TEXTURES; k++)
				if (!aside && test_textures[k].bits == test_pixel.samplers[0].bits)
					test_fill(k, k < 14 ? 0 : 1 + k % 3);
			port_pixel_kept_moved();
			memset(&test_counts, 0, sizeof(test_counts));
		}
		else
		{
			port_pixel_kept_moved();
			test_draw();
		}
		for (k = 0; k < TEST_WORDS; k++)
			test_target[k] = test_before[k] = (DWORD)(k * 2654435761u + d * 40503u);
		/* (the triangles lie at 1000) */
		for (k = 0; k < TEST_WORDS; k++)
			test_depth[k] = test_depth_before[k] = (DWORD)((k % TEST_WIDTH / 24 + k / TEST_WIDTH / 8 + d) % 3 ? 1200 : 900) << 8 | (k & 255);
		port_wide_exact = 0;   /* (no pixels side by side) */
		test_make();
		memcpy(test_first, test_target, sizeof(test_first));
		memcpy(test_target, test_before, sizeof(test_target));
		memcpy(test_depth_first, test_depth, sizeof(test_depth));
		memcpy(test_depth, test_depth_before, sizeof(test_depth));
		port_wide_exact = (int)exact;
#if PORT_WIDE_EIGHT
		for (k = 0; k < PORT_PLAN_BANDS; k++)
			port_wide_evens[k].row = -1;
#endif
		test_make();
#if PORT_WIDE_EIGHT
		for (k = 0; k < PORT_PLAN_BANDS; k++)
		{
			rows |= port_wide_evens[k].row >= 0;
			other |= port_wide_evens[k].row >= 0 && port_wide_evens[k].scaled && !port_wide_evens[k].given;
			off |= port_wide_evens[k].row >= 0 && port_wide_evens[k].given;
			move |= port_wide_evens[k].row >= 0 && port_wide_evens[k].moved;
		}
#endif
		for (k = 0; k < PORT_PLAN_POOL; k++)
			if (port_plan_pool[k].draws > last)
				last = (plan = &port_plan_pool[k])->draws;
		passes += rows;
		scaled += other;
		given += off;
		moved += move;
		alike += plan->alike != 0;
		far += test_far;
		for (k = 0; k < TEST_WORDS; k++)
		{
			bad += test_target[k] != test_first[k] || test_depth[k] != test_depth_first[k];
			written += test_target[k] != test_before[k];
		}
		if (bad && wrong++ < 8)
			fprintf(stderr, "even: draw %u: %lu words of %u wrong (rows %d, a moved read %d, one colour %x, far %d, %u triangles)\n",
				d, bad, TEST_WORDS, rows, test_moved, plan->alike, test_far, test_count);
	}
	printf("even: %u draws, %lu passes read by rows, %lu of them larger or smaller, %lu of them off the grid, %lu with a moved read, "
		"%lu with a stage of one colour, %lu with places past 2^23, %lu pixels written, %lu wrong\n", d, passes, scaled, given,
		moved, alike, far, written, wrong);
	return wrong != 0;
}
