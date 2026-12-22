/* port/speed/host/reads_test.c: a stage's eight reads of one level at once
   (graphics_pixel.c's port_wide8_flat, round 258) against the reads that
   take any lanes, a host C test of port/speed/test.py's. It takes
   graphics_pixel.c in whole, for the plan's own parts, and links nothing
   else of the port (the three things of other files it names are here).

   Each draw is a random stage: compressed blocks of the three kinds, 32-bit
   texels, a palette's indices or greys in the swizzled order, or 32-bit
   texels in rows, of any size and number of levels, flat or a cube map,
   under any address mode, filter and bias, on random bytes; some of the
   bytes are written over between draws, so blocks a tile kept change under
   it. Its spans walk along rows near each other, as a triangle's do (some
   jump anywhere, some coordinates are no number or far away), and each goes
   both ways, in two bands of their own: the parts the plan's combiners read
   and the counts must be the same bits. How many spans the new way took is
   counted too, by the kind of read.

   Prints "reads: <draws> draws, <spans> spans, <blocks> in blocks,
   <swizzled> swizzled, <rows> in rows, <cubes> of cube maps, <wrong>
   wrong", or "reads: no eight lanes here" on a machine without them. */

#include "../../graphics/graphics_pixel.c"

/* the other files' parts (no machine code is written here: the reads come
   before the combiners) */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];

void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	(void)length;
	(void)name;
	return NULL;
}

int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	(void)address;
	return 0;
}

#if PORT_WIDE_EIGHT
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

#define TEST_FACE (3u << 17)
#define TEST_BYTES (6 * TEST_FACE + 64)

static BYTE __attribute__((aligned(16))) test_bytes[TEST_BYTES];
static DWORD test_palette[256];
static struct port_pixel_plan test_plan;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts[2];

/* the bytes FROM to PAST made random (a block's ends come either way
   round, so in both forms) */
static void test_fill(size_t from, size_t past)
{
	for (; from < past; from++)
		test_bytes[from] = (BYTE)test_next(256);
}

/* a stage of any kind; its levels one after another in each face */
static void test_stage(void)
{
	static int const kinds[] = { PORT_TEXEL_DXT1, PORT_TEXEL_DXT3, PORT_TEXEL_DXT5, PORT_TEXEL_DXT1, PORT_TEXEL_DXT5,
		PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888, PORT_TEXEL_P8, PORT_TEXEL_Y8, PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888 };
	static DWORD const modes[] = { 1, 1, 1, 3, 3, 1, 3, 2, 4 };
	struct port_sampler *s = &test_pixel.samplers[0];
	unsigned which = test_next(11), blocks = which < 5, rows = which >= 9, level;
	DWORD offset = 0, width, height;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = kinds[which];
	s->bits = test_bytes;
	s->palette = test_palette;
	s->swizzled = !blocks && !rows;
	s->bytes = blocks ? 0 : s->kind == PORT_TEXEL_P8 || s->kind == PORT_TEXEL_Y8 ? 1 : 4;
	s->linear = rows && test_next(4);
	width = s->linear ? 1 + test_next(200) : 1u << test_next(9);
	height = s->linear ? 1 + test_next(120) : 1u << test_next(9);
	s->cube = !s->linear && test_next(4) == 0;
	if (s->cube)
		height = width;
	s->face_bytes = s->cube ? TEST_FACE : 0;
	s->depth = 1;
	s->width = width;
	s->height = height;
	s->levels = s->mip_levels = s->linear ? 1 : 1 + test_next(8);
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
	s->address_u = modes[test_next(9)];
	s->address_v = modes[test_next(9)];
	s->address_w = 1;
	s->border = test_next(0x10000) * 0x10001u;
	s->mag_filter = 1 + test_next(2);
	s->min_filter = 1 + test_next(2);
	s->mip_reads = s->mip_levels > 1 && test_next(4);
	s->mip_filter = s->mip_reads ? 1 + test_next(2) : 0;
	test_pixel.texture_modes[0] = s->cube ? 3 : 1;
}

__attribute__((target("avx2,fma"))) static unsigned long test_draws(unsigned long draws)
{
	unsigned long d, spans = 0, taken[4] = { 0 }, wrong = 0;
	unsigned i;
	test_fill(0, TEST_BYTES);
	for (i = 0; i < 256; i++)
		test_palette[i] = (test_next(65536) << 16) | test_next(65536);
	for (d = 0; d < draws; d++)
	{
		struct port_sampler const *s = &test_pixel.samplers[0];
		struct port_plan_texture *t = &test_plan.textures[0];
		float u = 0.0f, v = 0.0f, across, down, w, h, lod, far;
		int span, flat, count = 24;
		size_t at = test_next(TEST_FACE);
		test_fill(at, at + test_next(4096));
		test_stage();
		test_pixel.program = 1;
		test_pixel.definition.PSCombinerCount = 0x11001;
		test_plan.busy = 0;
		if (!port_plan_begin_in(&test_plan, &test_pixel) || !test_plan.wide || !t->fetch)
		{
			wrong++;
			break;
		}
		/* every part read, whatever the program */
		t->parts = t->held = 15;
		t->own = port_wide_own(t);
		flat = t->flat;
		port_wide_band_begin(&test_plan, 0);
		w = s->linear ? 1.0f : (float)s->width;
		h = s->linear ? 1.0f : (float)s->height;
		far = test_next(8) ? 3.0f : 3000.0f;
		across = powf(2.0f, 7.0f * test_part() - 2.5f) * (test_next(3) ? 1.0f : -1.0f);
		down = test_next(3) ? 0.0f : across * (test_part() - 0.5f);
		lod = test_next(3) ? 0.0f : 8.0f * test_part();
		for (span = 0; span < count; span++, spans++)
		{
			port_wide8_vec in[25], lods[PORT_TEXTURE_STAGES], got[2][16][4];
			unsigned lane, part, way;
			int whole = test_next(8) == 0;
			if (!(span & 7) || test_next(16) == 0)
			{
				u = (test_part() - 0.3f) * far * (s->linear ? 100.0f : (float)s->width);
				v = (test_part() - 0.3f) * far * (s->linear ? 100.0f : (float)s->height);
			}
			memset(in, 0, sizeof(in));
			memset(got, 0, sizeof(got));
			memset(test_counts, 0, sizeof(test_counts));
			for (lane = 0; lane < 8; lane++)
			{
				float x = u + across * (float)lane, y = v + down * (float)lane, own = lod;
				if (whole)
				{
					x = floorf(x) + 0.5f;
					y = floorf(y) + 0.5f;
				}
				((float *)&in[8])[lane] = x / w;
				((float *)&in[9])[lane] = y / h;
				((float *)&in[11])[lane] = 1.0f;
				if (s->cube)
				{
					((float *)&in[8])[lane] = 1.0f;
					((float *)&in[9])[lane] = x / w - 0.5f;
					((float *)&in[10])[lane] = y / h - 0.5f;
				}
				if (test_next(200) == 0)
					((float *)&in[8 + test_next(2)])[lane] = test_next(2) ? NAN : 1e9f;
				own += test_next(3) ? 0.0f : 0.1f * (float)lane * test_part();
				own = own < (float)(s->mip_levels - 1) ? own : (float)(s->mip_levels - 1);
				((float *)&lods[0])[lane] = s->mip_reads && (lod > 0.0f || test_next(40) == 0) ? own : 0.0f;
			}
			u += test_next(4) ? 8.0f * across : 0.0f;
			v += test_next(4) ? 0.0f : 1.0f;
			for (way = 0; way < 2; way++)
			{
				test_pixel.counts = &test_counts[way];
				t->flat = way ? 0 : flat;
				port_wide8_texture(&test_plan, &test_pixel, in, lods, 255, way, 0, test_pixel.texture_modes[0], got[way]);
			}
			t->flat = flat;
			for (part = 0; part < 4; part++)
				if (memcmp(&got[0][PORT_REG_T0][part], &got[1][PORT_REG_T0][part], sizeof(port_wide8_vec)) != 0)
					break;
			wrong += part < 4 || memcmp(&test_counts[0], &test_counts[1], sizeof(test_counts[0])) != 0;
			if (flat && s->cube)
				taken[3]++;
			else if (flat)
				taken[flat - 1] += port_wide8_flat(&test_pixel, t, s, t->level, in[8], in[9], &lods[0], 255, 0, 0, got[0][0]) != 0;
		}
	}
	printf("reads: %lu draws, %lu spans, %lu in blocks, %lu swizzled, %lu in rows, %lu of cube maps, %lu wrong\n", d, spans,
		taken[0], taken[1], taken[2], taken[3], wrong);
	return wrong;
}

int main(int argc, char **argv)
{
	if (!__builtin_cpu_supports("avx2") || !__builtin_cpu_supports("fma") || port_pixel_wide_lanes() != 8)
	{
		printf("reads: no eight lanes here\n");
		return 0;
	}
	return test_draws(argc > 1 ? strtoul(argv[1], NULL, 0) : 2000) != 0;
}
#else
int main(void)
{
	printf("reads: no eight lanes here\n");
	return 0;
}
#endif
