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
   it. Two draws in three take a texture an earlier one had, so its levels
   are kept worked out (round 259); what is told of the bytes written over
   is what the rasteriser tells: that memory's own change, a change
   anywhere, or, before some draw writes it, that draws write it. Its spans
   walk along rows near each other, as a triangle's do (some jump anywhere,
   some coordinates are no number or far away), and each goes both ways, in
   two bands of their own: the parts the plan's combiners read and the
   counts must be the same bits. How many spans the new way took is counted
   too, by the kind of read. After each draw every kept level's bytes are
   compared with the memory; and each kind of notice comes once in a fixed
   order first (test_notices).

   Prints "reads: <draws> draws, <spans> spans, <blocks> in blocks,
   <swizzled> swizzled, <rows> in rows, <cubes> of cube maps, <kept> of
   kept levels, <again> levels worked out again, <stale> of them stale,
   <wrong> wrong", or "reads: no eight lanes here" on a machine without
   them. */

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
static struct port_pixel_counts test_counts[3];

/* the bytes FROM to PAST made random (a block's ends come either way
   round, so in both forms) */
static void test_fill(size_t from, size_t past)
{
	for (; from < past; from++)
		test_bytes[from] = (BYTE)test_next(256);
}

/* the textures held from draw to draw, TEST_APART bytes from one to the next (a cube map from the first byte on) */
#define TEST_HELD 24
#define TEST_APART 65536u
static struct port_sampler test_held[TEST_HELD];
static unsigned test_place;   /* the last draw's; often the next one's too, written over between them */

/* the texture's levels read from the memory alone (KEPT 0), or as a draw's */
static void test_kept(struct port_plan_texture *t, int kept)
{
	unsigned face, level;
	for (level = 0; level < PORT_SAMPLER_LEVELS; level++)
	{
		t->level[level].kept = kept ? NULL : port_kept_none;
		for (face = 0; face < 6; face++)
			t->faces[face][level].kept = kept ? NULL : port_kept_none;
	}
}

/* some bytes written over, as the game or a draw writes them */
static void test_write(void)
{
	/* (at a texture's first bytes, or anywhere) */
	size_t at = test_next(4) ? test_place * TEST_APART + test_next(8192) : test_next(TEST_BYTES - 8192);
	size_t bytes = 1 + test_next(4096);
	unsigned way = test_next(8);
	if (way == 0 && test_place < 8)
	{
		/* memory a draw writes, told before it does: a range told before, or
		   another over the same texture (the
		   first eight textures' alone) */
		size_t from = test_place * TEST_APART + 16 * test_next(4), long_by = 1000 + 500 * test_next(12);
		port_pixel_kept_written(test_bytes + from, long_by);
		at = from + test_next(500);
		bytes = 1 + test_next(500);
	}
	else if (way == 0)
		way = 3;
	test_fill(at, at + bytes);
	if (test_next(16) == 0)
	{
		test_palette[test_next(256)] ^= 1u << test_next(32);
		way = 1;
	}
	if (way == 1)
		port_pixel_kept_moved();
	else if (way == 2)
	{
		port_pixel_kept_moved();
		port_pixel_kept_tidy(0, 0);
	}
	else if (way)
		port_pixel_kept_changes(test_bytes + at, bytes);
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
	unsigned place = test_next(3) ? test_place : test_next(TEST_HELD);
	struct port_sampler *held = &test_held[place];
	test_place = place;
	if (held->on && test_next(200))
	{
		*s = *held;
		goto way;
	}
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
	if (!s->cube)
		s->bits = test_bytes + place * TEST_APART;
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
	*held = *s;
way:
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

/* each way the memory under a kept level changes, once in a fixed order: a
   palette's texture read until it is kept, then told of and written over;
   the next read must have the new bytes. The ways that went wrong */
static unsigned long test_notices(void)
{
	static BYTE __attribute__((aligned(16))) bytes[6][64 * 64];
	static DWORD palettes[6][256];
	unsigned way, i;
	unsigned long wrong = 0;
	for (way = 0; way < 6; way++)
	{
		struct port_sampler s;
		struct port_plan_level l;
		struct port_kept_level const *k = port_kept_none;
		memset(&s, 0, sizeof(s));
		s.on = 1;
		s.kind = PORT_TEXEL_P8;
		s.bits = bytes[way];
		s.palette = palettes[way];
		s.swizzled = 1;
		s.bytes = 1;
		s.depth = s.levels = s.mip_levels = 1;
		s.width = s.height = s.pitch = 64;
		s.size = s.slice = 64 * 64;
		s.mips[0].width = s.mips[0].height = s.mips[0].pitch = 64;
		s.mips[0].depth = 1;
		s.mips[0].size = s.mips[0].slice = 64 * 64;
		s.address_u = s.address_v = s.address_w = 1;
		for (i = 0; i < 256; i++)
			palettes[way][i] = i * 0x01020304u + way;
		for (i = 0; i < 40 && (k == port_kept_none || !k); i++)
		{
			port_pixel_kept_moved();
			port_plan_level_of(&l, &s, 0);
			k = port_kept_of(&l);
		}
		if (!k || !k->texels || k->texels[0] != palettes[way][0])
		{
			wrong++;
			continue;
		}
		/* told, then written (0 to 2: anywhere, that memory alone, every
		   draw done; 3: a draw writes it; 4: its palette) */
		if (way == 0 || way == 4)
			port_pixel_kept_moved();
		else if (way == 1)
			port_pixel_kept_changes(bytes[way], 100);
		else if (way == 2)
		{
			port_pixel_kept_moved();
			port_pixel_kept_tidy(0, 0);
		}
		else if (way == 3)
			port_pixel_kept_written(bytes[way], 100);
		else
			port_pixel_kept_changes(&palettes[way][7], 4);
		if (way < 4)
			bytes[way][0] = 9;
		else
			palettes[way][0] = 0x12345678;
		port_plan_level_of(&l, &s, 0);
		k = port_kept_of(&l);
		wrong += way == 3 ? k != port_kept_none : !k || !k->texels || k->texels[0] != palettes[way][bytes[way][0]] ||
			k->texels[64] != k->texels[0];
	}
	return wrong;
}

__attribute__((target("avx2,fma"))) static unsigned long test_draws(unsigned long draws)
{
	unsigned long d, spans = 0, taken[4] = { 0 }, kept = 0, stale = 0, wrong = test_notices();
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
		if (test_next(6) == 0)
			test_write();
		if (test_next(3) == 0)
			port_pixel_kept_moved();   /* (a level is kept once read at several times) */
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
			port_wide8_vec in[25], lods[PORT_TEXTURE_STAGES], got[3][16][4];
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
			/* at once; any lanes, from the memory; any lanes, from the
			   kept levels too */
			for (way = 0; way < 3; way++)
			{
				test_pixel.counts = &test_counts[way];
				t->flat = way ? 0 : flat;
				if (way)
					test_kept(t, way == 2);
				port_wide8_texture(&test_plan, &test_pixel, in, lods, 255, way, 0, test_pixel.texture_modes[0], got[way]);
			}
			t->flat = flat;
			for (part = 0; part < 4; part++)
				if (memcmp(&got[0][PORT_REG_T0][part], &got[1][PORT_REG_T0][part], sizeof(port_wide8_vec)) != 0)
					break;
			wrong += part < 4 || memcmp(&test_counts[0], &test_counts[1], sizeof(test_counts[0])) != 0;
			for (part = 0; part < 4; part++)
				if (memcmp(&got[2][PORT_REG_T0][part], &got[1][PORT_REG_T0][part], sizeof(port_wide8_vec)) != 0)
					break;
			wrong += part < 4 || memcmp(&test_counts[2], &test_counts[1], sizeof(test_counts[0])) != 0;
			if (flat && s->cube)
				taken[3]++;
			else if (flat)
				taken[flat - 1] += port_wide8_flat(&test_pixel, t, s, t->level, in[8], in[9], &lods[0], 255, 0, 0, got[0][0]) != 0;
			if (flat && !s->cube)
				kept += t->level[(int)((float *)&lods[0])[0]].kept && t->level[(int)((float *)&lods[0])[0]].kept->texels;
		}
		/* the kept levels this draw read hold the memory's bytes as they are */
		for (i = 0; !s->cube && i < s->mip_levels; i++)
		{
			struct port_kept_level const *k = t->level[i].kept;
			stale += k && k->texels && (memcmp(k->from, k->bits, k->bytes) != 0 ||
				(k->palette && memcmp(k->from + port_kept_palette_at(k->bytes), k->palette, 1024) != 0));
		}
	}
	printf("reads: %lu draws, %lu spans, %lu in blocks, %lu swizzled, %lu in rows, %lu of cube maps, %lu of "
		"kept levels, %llu levels worked out again, %lu of them stale, %lu wrong\n", d, spans, taken[0], taken[1], taken[2], taken[3], kept,
		port_kept_told(5), stale, wrong);
	return wrong + stale;
}

int main(int argc, char **argv)
{
	if (!__builtin_cpu_supports("avx2") || !__builtin_cpu_supports("fma") || port_pixel_wide_lanes() != 8)
	{
		printf("reads: no eight lanes here\n");
		return 0;
	}
	/* (a second number: another run of random draws) */
	test_state ^= argc > 2 ? strtoull(argv[2], NULL, 0) * 0x9e3779b97f4a7c15ull : 0;
	return test_draws(argc > 1 ? strtoul(argv[1], NULL, 0) : 2000) != 0;
}
#else
int main(void)
{
	printf("reads: no eight lanes here\n");
	return 0;
}
#endif
