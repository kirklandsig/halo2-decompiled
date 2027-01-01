/* port/speed/host/wide_reads_test.c checks eight simultaneous texture
   reads against the general reader and checks cached levels against memory.
   This host C test for port/speed/test.py includes graphics_plan.c,
   graphics_wide.c and graphics_kept.c to access their internal state.

   Start at test_draws for the order of the checks. In test_span each
   group of eight pixels goes through three paths. The first can use
   PORT_W(flat) from graphics_pixel_lanes_flat.h. The other two use the
   general reader, first with direct memory reads and then with cached
   levels allowed. Both comparisons use the direct reads as the reference.

   Each draw is a random stage: compressed blocks of the three kinds, 32-bit
   texels, a palette's indices, grays or pairs in the swizzled order, or 32-bit
   texels in rows, flat or a cube map. Linear textures are at most 200 by 120
   with one level. Other textures have power-of-two sides up to 256 and one
   to eight levels. Signed pairs exclude border addressing. The test uses
   point or linear filtering on random bytes. Some of
   the bytes are written over between draws, so blocks a tile kept change under
   it. Two draws in three try the last draw's place, so its levels can stay
   cached; what is told of the bytes written over is what the rasterizer
   tells: that memory's own change, a change anywhere, or, before some draw
   writes it, that draws write it. Its spans walk along rows near each other,
   as a triangle's do (some jump anywhere, some coordinates are NaN or far
   away), and each goes three ways, in three bands of their own: all four parts
   and the counts must be the same bits. The test counts successful extra
   flat reads by kind, and how many cube map spans have a flat reader
   available, even when the lanes select different faces. After each
   draw apart from cube maps the kept levels' bytes are compared with the
   memory. First come the kinds of notice in a fixed order (test_notices) and
   the marks of notices of some memory alone, in lists of several lengths with
   levels anywhere in the 4 GB (test_marks), then reads in one epoch
   (test_beats). Volumes come before the draws, against the plain read of
   each of their pixels (test_volumes).

   Prints "wide_reads: <draws> draws, <spans> spans, <blocks> in blocks,
   <swizzled> swizzled, <rows> in rows, <pairs> of pairs, <cubes> of cube maps,
   <kept> of kept levels, <again> levels worked out again, <stale> of them
   stale, <volumes> of volumes, <past> pixels past a border, <wrong> wrong", or
   "wide_reads: no eight lanes here" if eight lanes are unavailable or the
   chosen form differs from the one under test. The total for
   "levels worked out again" includes changes detected even when the
   cache stops keeping the level. */

#include "../../graphics/graphics_plan.c"
#include "../../graphics/graphics_wide.c"
#include "../../graphics/graphics_kept.c"

/* the form of eight lanes under test: AVX2's, or (TEST_HALVES) by halves */
#ifdef TEST_HALVES
#define TEST_W(name) port_wideh_##name
#define TEST_FORM PORT_FORM_HALVES
#else
#define TEST_W(name) port_wide8_##name
#define TEST_FORM PORT_FORM_EIGHT
#endif
#if !PORT_WIDE_AVX2
#define TEST_STEPS
#elif defined(TEST_HALVES)
#define TEST_STEPS __attribute__((target("sse4.1")))
#else
#define TEST_STEPS __attribute__((target("avx2,fma")))
#endif

#if PORT_WIDE_EIGHT
#include "test_random.h"
#include "test_target.h"

/* the bytes kept for a cube map's face: room for 256 by 256 words and the
   smaller levels, which take a third more */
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
static unsigned test_place;   /* the last draw's slot, often reused and sometimes overwritten */

/* Set how the texture's levels are read. With KEPT 0 they are read from the
   memory alone. Else the choice is open again, as when a draw begins, and a
   reader can ask the cache. */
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

/* Write over some bytes, as the game or a draw does, and tell the cache.
   WAY is what the cache is told:
     0      before the write, that a draw writes this memory (the first eight
            places alone, else 3)
     1      a change anywhere
     2      a change anywhere, with every draw done
     3 to 7 a change of just these bytes
   Now and then a palette entry changes too, and WAY becomes 1. */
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

/* Choose point or linear filtering and, when levels are available, whether to read them. */
static inline __attribute__((always_inline)) void test_random_filters(struct port_sampler *s)
{
	s->mag_filter = D3DTEXF_POINT + test_next(2);
	s->min_filter = D3DTEXF_POINT + test_next(2);
	s->mip_reads = s->mip_levels > 1 && test_next(4);
	s->mip_filter = s->mip_reads ? D3DTEXF_POINT + test_next(2) : D3DTEXF_NONE;
}

/* Make a stage of any kind, or take the texture held at its place, and give
   it address modes and filters. A texture's levels lie one after another in
   each face. WHICH picks from KINDS: the first five are compressed blocks,
   the last two lie in rows, and the rest are swizzled. */
static void test_stage(void)
{
	static int const kinds[] = { PORT_TEXEL_DXT1, PORT_TEXEL_DXT3, PORT_TEXEL_DXT5, PORT_TEXEL_DXT1, PORT_TEXEL_DXT5,
		PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888, PORT_TEXEL_P8, PORT_TEXEL_Y8, PORT_TEXEL_PAIR, PORT_TEXEL_ARGB8888,
		PORT_TEXEL_XRGB8888 };
	static DWORD const modes[] = { D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP,
		D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP, D3DTADDRESS_WRAP, D3DTADDRESS_CLAMP, TEST_ADDRESS_MIRROR, D3DTADDRESS_BORDER };
	struct port_sampler *s = &test_pixel.samplers[0];
	unsigned which = test_next(12), blocks = which < 5, rows = which >= 10;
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
	s->kind = kinds[which] + (kinds[which] == PORT_TEXEL_PAIR ? (int)test_next(16) : 0);
	s->bits = test_bytes;
	s->palette = test_palette;
	s->swizzled = !blocks && !rows;
	s->bytes = blocks ? 0 : port_wide_bytes(port_wide_kind(s->kind));
	s->linear = rows && test_next(4);
	s->width = s->linear ? 1 + test_next(200) : 1u << test_next(9);
	s->height = s->linear ? 1 + test_next(120) : 1u << test_next(9);
	s->cube = !s->linear && test_next(4) == 0;
	if (s->cube)
		s->height = s->width;
	s->face_bytes = s->cube ? TEST_FACE : 0;
	if (!s->cube)
		s->bits = test_bytes + place * TEST_APART;
	s->depth = 1;
	s->mip_levels = s->linear ? 1 : 1 + test_next(8);
	test_levels_in_memory(s, blocks ? s->kind == PORT_TEXEL_DXT1 ? 8 : 16 : s->bytes);
	*held = *s;
way:
	/* (signed parts beside a border go another way: the border is the last of the modes) */
	s->address_u = modes[test_next(port_wide_signs_of(s) ? 8 : 9)];
	s->address_v = modes[test_next(port_wide_signs_of(s) ? 8 : 9)];
	s->address_w = D3DTADDRESS_WRAP;
	s->border = test_next(0x10000) * 0x10001u;
	test_random_filters(s);
	test_pixel.texture_modes[0] = s->cube ? PORT_MODE_CUBE : PORT_MODE_FLAT;
}

/* Check which cached levels a reported memory change marks. A level
   should be marked if the range touches any byte of the level or its
   palette. The test uses made-up addresses and never reads their memory.
   Many ranges start or end close to a level's boundaries.
   Every level's checked is set to 7 before a change is reported. The
   report marks a level by setting checked to 0, so a 7 that stays is a
   level left alone.
   Clear the table of cached levels before returning. Return the number
   of incorrect marks plus one if fewer than 2000 overlaps occur. */
static unsigned long test_marks(void)
{
	static unsigned const sizes[] = { 1, 2, 3, 4, 5, 6, 7, 8, 50, 1001, 6000 };
	unsigned which, ask, i;
	unsigned long wrong = 0, marked = 0;
	for (which = 0; which < sizeof(sizes) / sizeof(sizes[0]); which++)
	{
		unsigned levels = sizes[which];
		port_kept_span_count = 0;
		for (i = 0; i < levels; i++)
		{
			struct port_kept_level *k = &port_kept_levels[i];
			/* (some over the middle of the addresses, where a signed
			   number turns) */
			uint32_t at = test_next(16) ? 0x10000u + test_next(0xffc0) * 0x10000u + test_next(0x10000) : 0x80000000u - test_next(3000);
			k->bits = (BYTE const *)(uintptr_t)at;
			k->bytes = 1 + test_next(test_next(2) ? 100 : 60000);
			k->palette = test_next(3) ? NULL : (void *)(uintptr_t)(0x10000u + test_next(0xffc0) * 0x10000u + 4 * test_next(0x4000));
			port_kept_list(k);
		}
		for (ask = 0; ask < 400; ask++)
		{
			struct port_kept_level const *k = &port_kept_levels[test_next(levels)];
			uint32_t first = (uint32_t)(uintptr_t)(k->palette && test_next(2) ? (BYTE const *)k->palette : k->bits);
			uint32_t bytes = 1 + test_next(test_next(2) ? 40 : 65536), at;
			switch (test_next(4))
			{
			case 0: at = first - bytes + test_next(2); break;
			case 1: at = (uint32_t)(uintptr_t)k->bits + (uint32_t)k->bytes - test_next(2); break;
			case 2: at = first + test_next(1024); break;
			default: at = 0x10000u + test_next(0xffc0) * 0x10000u; break;
			}
			for (i = 0; i < levels; i++)
				port_kept_levels[i].checked = 7;
			port_pixel_kept_changes((void const *)(uintptr_t)at, bytes);
			for (i = 0; i < levels; i++)
			{
				int over = port_kept_over(&port_kept_levels[i], (BYTE const *)(uintptr_t)at, (BYTE const *)(uintptr_t)(at + bytes));
				marked += (unsigned long)over;
				wrong += port_kept_levels[i].checked != (over ? 0u : 7u);
			}
		}
	}
	memset(port_kept_levels, 0, sizeof(port_kept_levels));
	port_kept_span_count = 0;
	return wrong + (marked < 2000);
}

/* Check six ways to report a change to a cached texture or its palette.
   Return the number of cases that fail. Each case reads the texture
   until the cache holds it, reports a change and writes new bytes.
   If a draw writes the texture, the next lookup must return port_kept_none
   so the reader uses memory directly. In the other cases the cached
   texels must reflect the new bytes. */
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
		s.bytes = s.depth = s.mip_levels = 1;
		s.width = s.height = 64;
		test_levels_in_memory(&s, 1);
		s.address_u = s.address_v = s.address_w = D3DTADDRESS_WRAP;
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
		/* Report a change before writing. Cases 0 through 2 report a
		   change anywhere, a change to this texture, and a change
		   followed by completion of all draws. Case 3 reports a draw
		   that writes the texture. Cases 4 and 5 change palette entry 0.
		   Case 4 reports a change anywhere. Case 5 reports only entry 7
		   to check that a change anywhere in the palette marks the level. */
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

/* Read level zero three times and return whether the cached first texel then matches memory. */
static int test_cached_texel_matches(struct port_sampler const *s)
{
	struct port_plan_level level;
	struct port_kept_level const *kept = port_kept_none;
	unsigned i;
	for (i = 0; i < 3; i++)
	{
		port_plan_level_of(&level, s, 0);
		kept = port_kept_of(&level);
	}
	return kept && kept->texels && memcmp(kept->texels, s->bits, 4) == 0;
}

/* Check that the cache can recognize repeated reads of a level while
   port_kept_epoch stays fixed, as on a loading screen. Return the number
   of failed checks, including any change to port_kept_epoch.

   Each draw advances port_kept_beats. The cache builds a level after
   four reads spaced at least PORT_KEPT_APART beats apart. The first
   twelve consecutive draws must not suffice. A reported change must update
   the cached texels. A draw that writes the memory must prevent caching
   until the write is old enough. Check this again after the beat counter
   advances by more than half its range. */
static unsigned long test_beats(void)
{
	static BYTE __attribute__((aligned(16))) bytes[64 * 64 * 4];
	struct port_sampler s;
	struct port_plan_level l;
	struct port_kept_level const *k = port_kept_none;
	unsigned long wrong = 0, now = port_kept_epoch;
	unsigned i, beat;
	memset(&s, 0, sizeof(s));
	s.on = s.swizzled = 1;
	s.kind = PORT_TEXEL_ARGB8888;
	s.bits = bytes;
	s.bytes = 4;
	s.depth = s.mip_levels = 1;
	s.width = s.height = 64;
	test_levels_in_memory(&s, 4);
	s.address_u = s.address_v = s.address_w = D3DTADDRESS_WRAP;
	for (i = 0; i < sizeof(bytes); i++)
		bytes[i] = (BYTE)test_next(256);
	/* twelve draws one after another: too near each other to count */
	for (i = 0; i < 12; i++)
	{
		port_pixel_kept_beat();
		port_plan_level_of(&l, &s, 0);
		wrong += port_kept_of(&l) != port_kept_none;
	}
	/* a frame of twenty draws has one of it: kept within five frames */
	for (i = 0; i < 5 && k == port_kept_none; i++)
	{
		for (beat = 0; beat < 20; beat++)
			port_pixel_kept_beat();
		port_plan_level_of(&l, &s, 0);
		k = port_kept_of(&l);
	}
	wrong += !k || !k->texels || memcmp(k->texels, bytes, 4) != 0;
	port_pixel_kept_changes(bytes, 4);
	bytes[0] ^= 0xff;
	port_plan_level_of(&l, &s, 0);
	k = port_kept_of(&l);
	wrong += !k || !k->texels || memcmp(k->texels, bytes, 4) != 0;
	/* a draw writes the memory; long after the last one it is looked at again */
	port_pixel_kept_written(bytes, 256);
	bytes[0] ^= 0xff;
	port_plan_level_of(&l, &s, 0);
	wrong += port_kept_of(&l) != port_kept_none;
	for (beat = 0; beat < PORT_KEPT_WRITTEN; beat++)
		port_pixel_kept_beat();
	wrong += !test_cached_texel_matches(&s);
	/* so it is however long after: here the beats have gone past half of all their numbers since a draw wrote it */
	port_pixel_kept_written(bytes, 256);
	bytes[0] ^= 0xff;
	for (i = 0; i < 2; i++)
	{
		port_kept_beats += PORT_KEPT_WRITTEN;
		port_pixel_kept_tidy(0, 0);
	}
	port_kept_beats += ~0ul / 4 * 3;
	wrong += !test_cached_texel_matches(&s);
	return wrong + (now != port_kept_epoch);
}

/* Set up a random volume for the first stage. Choose among formats
   that use one, two or four bytes per texel. Each side ranges from
   1 to 32 texels and can use any of the four address modes. The border
   can have one value for all channels, a gray value with its own alpha
   or any color. */
static void test_random_volume(struct port_sampler *s)
{
	static int const kinds[] = { PORT_TEXEL_AY8, PORT_TEXEL_AY8, PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888, PORT_TEXEL_Y8, PORT_TEXEL_A8,
		PORT_TEXEL_A8Y8, PORT_TEXEL_P8, PORT_TEXEL_ARGB4444, PORT_TEXEL_PAIR };
	static unsigned const modes[] = { D3DTADDRESS_BORDER, D3DTADDRESS_BORDER, D3DTADDRESS_BORDER,
		D3DTADDRESS_CLAMP, D3DTADDRESS_WRAP, TEST_ADDRESS_MIRROR };
	unsigned const all_border = test_next(2);
	s->on = s->volume = s->swizzled = 1;
	s->kind = kinds[test_next(10)];
	s->bytes = port_wide_bytes(s->kind);
	s->bits = test_bytes + 4 * test_next(1000);
	s->palette = test_palette;
	s->width = 1u << test_next(6);
	s->height = 1u << test_next(6);
	s->depth = 1u << test_next(6);
	s->mip_levels = 1 + test_next(4);
	test_levels_in_memory(s, s->bytes);
	s->address_u = all_border ? D3DTADDRESS_BORDER : modes[test_next(6)];
	s->address_v = all_border ? D3DTADDRESS_BORDER : modes[test_next(6)];
	s->address_w = all_border ? D3DTADDRESS_BORDER : modes[test_next(6)];
	s->border = test_next(3) == 0 ? 0 : test_next(3) == 0 ? test_next(256) * 0x01010101u : test_next(2) ?
		test_next(256) * 0x010101u | test_next(256) << 24 : test_word();
	test_random_filters(s);
}

/* A span has two four-part colors, four coordinates per texture stage and a fog factor. */
enum
{
	TEST_STAGE0_U = 8, TEST_STAGE0_V, TEST_STAGE0_W, TEST_STAGE0_Q,
	TEST_INPUT_COUNT = TEST_STAGE0_U + 4 * PORT_TEXTURE_STAGES + 1
};

/* the places and the levels of eight pixels in a volume, now and then one
   that is NaN or very far */
TEST_STEPS static void test_random_span(struct port_sampler const *s, TEST_W(vec) in[TEST_INPUT_COUNT],
	TEST_W(vec) lods[PORT_TEXTURE_STAGES])
{
	float from[3], step[3], out = test_next(2) ? 1.0f : 3.0f;
	unsigned lane, k;
	memset(in, 0, TEST_INPUT_COUNT * sizeof(in[0]));
	memset(lods, 0, PORT_TEXTURE_STAGES * sizeof(lods[0]));
	for (k = 0; k < 3; k++)
	{
		from[k] = out * (1.6f * test_part() - 0.3f);
		step[k] = test_next(3) ? 0.2f * (test_part() - 0.5f) : 0.0f;
	}
	for (lane = 0; lane < 8; lane++)
	{
		for (k = 0; k < 3; k++)
			((float *)&in[TEST_STAGE0_U + k])[lane] = from[k] + step[k] * (float)lane;
		((float *)&in[TEST_STAGE0_Q])[lane] = 1.0f;
		if (test_next(400) == 0)
		{
			float const odd = test_next(2) ? NAN : 1e9f;
			((float *)&in[TEST_STAGE0_U + test_next(3)])[lane] = odd;
		}
		((float *)&lods[0])[lane] = s->mip_reads && test_next(3) ? 1.1f * (float)s->mip_levels * test_part() : 0.0f;
	}
}

/* eight pixels of the volume read at once, by fours, and each by itself; the
   held parts that differ, plus one for any count mismatch. *BORDERED
   counts pixels with a border coordinate outside [0, 1) or NaN. */
TEST_STEPS static unsigned test_volume_span(struct port_sampler const *s, struct port_plan_texture const *t, unsigned long *bordered)
{
	TEST_W(vec) in[TEST_INPUT_COUNT], lods[PORT_TEXTURE_STAGES], got[16][4];
	port_wide4_vec in4[TEST_INPUT_COUNT], lods4[PORT_TEXTURE_STAGES], got4[2][16][4];
	struct port_wide_read const *read = &port_wide_bands[0].reads[0];
	unsigned lane, part, k, bad = 0;
	test_random_span(s, in, lods);
	memset(test_counts, 0, sizeof(test_counts));
	test_pixel.counts = &test_counts[0];
	TEST_W(texture)(read, in, lods, 255, got);
	test_pixel.counts = &test_counts[1];
	for (k = 0; k < 2; k++)
	{
		memset(in4, 0, sizeof(in4));
		memset(lods4, 0, sizeof(lods4));
		for (part = TEST_STAGE0_U; part <= TEST_STAGE0_Q; part++)
			memcpy(&in4[part], (float *)&in[part] + 4 * k, sizeof(in4[0]));
		memcpy(&lods4[0], (float *)&lods[0] + 4 * k, sizeof(lods4[0]));
		port_wide4_texture(read, in4, lods4, 15, got4[k]);
	}
	test_pixel.counts = &test_counts[2];
	for (lane = 0; lane < 8; lane++)
	{
		float right[4];
		float u = ((float *)&in[TEST_STAGE0_U])[lane];
		float v = ((float *)&in[TEST_STAGE0_V])[lane];
		float w = ((float *)&in[TEST_STAGE0_W])[lane];
		port_sample_volume(&test_pixel, s, u, v, w, ((float *)&lods[0])[lane], right);
		*bordered += (s->address_u == D3DTADDRESS_BORDER && !(u >= 0.0f && u < 1.0f)) ||
			(s->address_v == D3DTADDRESS_BORDER && !(v >= 0.0f && v < 1.0f)) ||
			(s->address_w == D3DTADDRESS_BORDER && !(w >= 0.0f && w < 1.0f));
		for (part = 0; part < 4; part++)
			if ((t->held >> part) & 1)
				bad += memcmp((float *)&got[PORT_REG_T0][part] + lane, &right[part], 4) != 0 ||
					memcmp((float *)&got4[lane / 4][PORT_REG_T0][part] + lane % 4, &right[part], 4) != 0;
	}
	return bad + (memcmp(&test_counts[0], &test_counts[2], sizeof(test_counts[0])) != 0 ||
		memcmp(&test_counts[1], &test_counts[2], sizeof(test_counts[0])) != 0);
}

/* the plan of the pixel state for a draw that reads its first stage alone;
   whether it takes several pixels at once */
static int test_plan_of(void)
{
	test_pixel.program = 1;
	test_pixel.definition.PSCombinerCount = TEST_SEPARATE_CONSTANTS | 1;
	test_plan.busy = 0;
	return port_plan_begin_in(&test_plan, &test_pixel) && test_plan.wide;
}

/* volumes against the plain read of each pixel (port_sample_volume). Half of
   the spans start over a wider range, often well outside. The parts are
   asked for as a program does, all of them or some. Return the number of
   spans that went wrong. If the plan or volume reader is unavailable,
   stop and add one failure. */
static unsigned long test_volumes(unsigned long *spans, unsigned long *bordered)
{
	struct port_sampler *s = &test_pixel.samplers[0];
	struct port_plan_texture *t = &test_plan.textures[0];
	unsigned long wrong = 0, d;
	for (d = 0; d < 3000; d++)
	{
		unsigned span;
		memset(&test_pixel, 0, sizeof(test_pixel));
		test_random_volume(s);
		test_pixel.texture_modes[0] = PORT_MODE_VOLUME;
		if (!test_plan_of() || !t->fetch_volume)
			return wrong + 1;
		t->parts = t->held = test_next(3) ? 15 : 1 + 2 * test_next(8);
		t->held |= (t->alpha_one ? 8 : 0) | (t->gray == 4 ? 15 : t->gray == 3 ? 7 : 0);
		t->own = port_wide_own(t);
		port_wide_band_begin(&test_plan, 0, &test_pixel);
		for (span = 0; span < 12; span++, ++*spans)
		{
			unsigned const bad = test_volume_span(s, t, bordered);
			if (bad && wrong++ < 4)
				fprintf(stderr, "wide_reads: a volume of kind %d, modes %lu %lu %lu, border %08lx, parts %x: %u wrong\n", s->kind,
					(unsigned long)s->address_u, (unsigned long)s->address_v, (unsigned long)s->address_w,
					(unsigned long)s->border, (unsigned)t->parts, bad);
		}
	}
	return wrong;
}

/* where a draw's spans read: along a line of the texture, in texels */
struct test_line
{
	float u, v, across, down, lod, far;
};

static void test_new_line(struct test_line *line)
{
	line->far = test_next(8) ? 3.0f : 3000.0f;
	line->across = powf(2.0f, 7.0f * test_part() - 2.5f) * (test_next(3) ? 1.0f : -1.0f);
	line->down = test_next(3) ? 0.0f : line->across * (test_part() - 0.5f);
	line->lod = test_next(3) ? 0.0f : 8.0f * test_part();
}

/* the next eight pixels of the line, begun again when FRESH; now and then in
   the middles of texels, or with one that is NaN or very far */
TEST_STEPS static void test_line_span(struct test_line *line, struct port_sampler const *s, int fresh, TEST_W(vec) in[TEST_INPUT_COUNT],
	TEST_W(vec) lods[PORT_TEXTURE_STAGES])
{
	float const wide = s->linear ? 1.0f : (float)s->width, high = s->linear ? 1.0f : (float)s->height;
	int const whole = test_next(8) == 0;
	unsigned lane;
	memset(in, 0, TEST_INPUT_COUNT * sizeof(in[0]));
	if (fresh || test_next(16) == 0)
	{
		line->u = (test_part() - 0.3f) * line->far * (s->linear ? 100.0f : wide);
		line->v = (test_part() - 0.3f) * line->far * (s->linear ? 100.0f : high);
	}
	for (lane = 0; lane < 8; lane++)
	{
		float x = line->u + line->across * (float)lane, y = line->v + line->down * (float)lane, own = line->lod;
		if (whole)
		{
			x = floorf(x) + 0.5f;
			y = floorf(y) + 0.5f;
		}
		/* (a cube map's: a direction with its first part set to 1) */
		((float *)&in[TEST_STAGE0_U])[lane] = s->cube ? 1.0f : x / wide;
		((float *)&in[TEST_STAGE0_V])[lane] = s->cube ? x / wide - 0.5f : y / high;
		((float *)&in[TEST_STAGE0_W])[lane] = s->cube ? y / high - 0.5f : 0.0f;
		((float *)&in[TEST_STAGE0_Q])[lane] = 1.0f;
		if (test_next(200) == 0)
		{
			float const odd = test_next(2) ? NAN : 1e9f;
			((float *)&in[TEST_STAGE0_U + test_next(2)])[lane] = odd;
		}
		own += test_next(3) ? 0.0f : 0.1f * (float)lane * test_part();
		own = own < (float)(s->mip_levels - 1) ? own : (float)(s->mip_levels - 1);
		((float *)&lods[0])[lane] = s->mip_reads && (line->lod > 0.0f || test_next(40) == 0) ? own : 0.0f;
	}
	line->u += test_next(4) ? 8.0f * line->across : 0.0f;
	line->v += test_next(4) ? 0.0f : 1.0f;
}

/* whether two ways gave the first stage's texels and the counts alike */
static int test_alike(TEST_W(vec) const a[16][4], TEST_W(vec) const b[16][4], struct port_pixel_counts const *of_a,
	struct port_pixel_counts const *of_b)
{
	return memcmp(a[PORT_REG_T0], b[PORT_REG_T0], sizeof(a[0])) == 0 && memcmp(of_a, of_b, sizeof(*of_a)) == 0;
}

/* Whether the counts of a cube map's eight reads are those that port_lookup_lod gives them one by one. LODS has their
   levels: each above 0 counts as a texture made smaller, and each above a quarter also as a read past the first level. */
static int test_counted(TEST_W(vec) const *lods, struct port_pixel_counts const *counts)
{
	unsigned lane, minified = 0, past = 0;
	for (lane = 0; lane < 8; lane++)
	{
		float const lod = ((float const *)lods)[lane];
		minified += lod > 0.0f;
		past += lod > 0.25f;
	}
	return counts->lookups_minified == minified && counts->lookups_past_level0 == past;
}

/* the counts of the spans taken: a flat texture's by its kind of read (enum port_flat_read), and cube maps' */
enum { TEST_CUBES = PORT_FLAT_PAIRS + 1, TEST_WAYS };

/* Read one span three ways and return how many comparisons fail.
   Two of them compare the texels and the counts of the first and the
   third way with the second, the general reader's direct memory reads.
   For a cube map one more compares the first way's counts with the
   levels of the eight pixels. The first way can read eight pixels at
   once. The third can use cached levels.
   TAKEN counts successful eight-pixel reads by kind and cube map
   spans with a flat reader available, even when the lanes select
   different faces. For non-cube textures with a flat read
   available, *KEPT counts spans where the level selected by the
   first lane's integer level index has cached texels. */
TEST_STEPS static unsigned test_span(struct test_line *line, int fresh, struct port_plan_texture *t, unsigned long taken[TEST_WAYS],
	unsigned long *kept)
{
	struct port_sampler const *s = &test_pixel.samplers[0];
	TEST_W(vec) in[TEST_INPUT_COUNT], lods[PORT_TEXTURE_STAGES], got[3][16][4];
	enum port_flat_read const flat = t->flat;
	unsigned way, wrong;
	memset(got, 0, sizeof(got));
	memset(test_counts, 0, sizeof(test_counts));
	test_line_span(line, s, fresh, in, lods);
	for (way = 0; way < 3; way++)
	{
		test_pixel.counts = &test_counts[way];
		t->flat = way ? PORT_FLAT_NONE : flat;
		if (way)
			test_kept(t, way == 2);
		TEST_W(texture)(&port_wide_bands[way].reads[0], in, lods, 255, got[way]);
	}
	t->flat = flat;
	/* (before the read below, which counts too) */
	wrong = !test_alike(got[0], got[1], &test_counts[0], &test_counts[1]) +
		!test_alike(got[2], got[1], &test_counts[2], &test_counts[1]) + (s->cube && !test_counted(&lods[0], &test_counts[0]));
	if (flat && s->cube)
		taken[TEST_CUBES]++;
	else if (flat)
	{
		struct port_kept_level const *level = t->level[(int)((float *)&lods[0])[0]].kept;
		taken[flat] += TEST_W(flat)(&port_wide_bands[0].reads[0], t->level, in[TEST_STAGE0_U], in[TEST_STAGE0_V],
			lods[0], 255, got[0][0]) != 0;
		*kept += level && level->texels;
	}
	return wrong;
}

/* the kept levels of a texture just read that do not hold the memory's bytes, apart from cube maps */
static unsigned test_stale(struct port_sampler const *s, struct port_plan_texture const *t)
{
	unsigned level, stale = 0;
	for (level = 0; !s->cube && level < s->mip_levels; level++)
	{
		struct port_kept_level const *k = t->level[level].kept;
		stale += k && k->texels && (memcmp(k->from, k->bits, k->bytes) != 0 ||
			(k->palette && memcmp(k->from + port_kept_palette_at(k->bytes), k->palette, 1024) != 0));
	}
	return stale;
}

static unsigned long test_draws(unsigned long draws)
{
	unsigned long d, spans = 0, taken[TEST_WAYS] = { 0 }, kept = 0, stale = 0, slices = 0, bordered = 0, wrong = test_marks() + test_notices();
	struct port_sampler const *s = &test_pixel.samplers[0];
	struct port_plan_texture *t = &test_plan.textures[0];
	unsigned i;
	wrong += test_beats();
	test_fill(0, TEST_BYTES);
	for (i = 0; i < 256; i++)
		test_palette[i] = test_word();
	wrong += test_volumes(&slices, &bordered);
	memset(&test_pixel, 0, sizeof(test_pixel));
	for (d = 0; d < draws; d++)
	{
		struct test_line line;
		if (test_next(6) == 0)
			test_write();
		if (test_next(3) == 0)
			port_pixel_kept_moved();   /* (spaced reads can lead to caching) */
		test_stage();
		if (!test_plan_of() || !t->fetch)
		{
			wrong++;
			break;
		}
		/* every part read, whatever the program */
		t->parts = t->held = 15;
		t->own = port_wide_own(t);
		for (i = 0; i < 3; i++)
			port_wide_band_begin(&test_plan, i, &test_pixel);   /* (a band for each way) */
		test_new_line(&line);
		for (i = 0; i < 24; i++, spans++)
			wrong += test_span(&line, i % 8 == 0, t, taken, &kept);
		stale += test_stale(s, t);
	}
	printf("wide_reads: %lu draws, %lu spans, %lu in blocks, %lu swizzled, %lu in rows, %lu of pairs, %lu of cube maps, "
		"%lu of kept levels, %llu levels worked out again, %lu of them stale, %lu of volumes, %lu pixels past a border, "
		"%lu wrong\n", d, spans, taken[PORT_FLAT_BLOCKS], taken[PORT_FLAT_SWIZZLED], taken[PORT_FLAT_ROWS],
		taken[PORT_FLAT_PAIRS], taken[TEST_CUBES], kept, port_kept_count_of(PORT_TOLD_CHANGED), stale, slices,
		bordered, wrong);
	return wrong + stale;
}

int main(int argc, char **argv)
{
	if (port_form() != TEST_FORM)
	{
		printf("wide_reads: no eight lanes here\n");
		return 0;
	}
	/* (a second number: another run of random draws) */
	test_state ^= argc > 2 ? strtoull(argv[2], NULL, 0) * 0x9e3779b97f4a7c15ull : 0;
	return test_draws(argc > 1 ? strtoul(argv[1], NULL, 0) : 2000) != 0;
}
#else
int main(void)
{
	printf("wide_reads: no eight lanes here\n");
	return 0;
}
#endif
