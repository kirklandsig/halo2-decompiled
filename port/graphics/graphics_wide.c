/* port/graphics/graphics_wide.c: shade four or eight pixels of a span at once.
   Each vector holds one input or colour component, one pixel per lane.
   port_form chooses four lanes, eight in two groups of four, or eight
   with AVX2 and FMA. The end of this file builds graphics_pixel_lanes.h
   for each available form.

   Start with port_plan_wide_of. Once per draw it decides which stages can
   run this way and how they read their textures. port_wide_band_begin and
   port_wide_triangle_begin then set a band up. The lanes work out the level, texel
   coordinates and weights. port_wide_edges handles address modes the
   lanes cannot handle directly.

   Each colour texel fits in one 32-bit ARGB word. Its components are
   multiples of 1/255 (a four-bit value n gives 17*n/255). A compressed
   block expands to sixteen words in a stage's tile. The lanes filter the
   components the combiners need, along each row and then between rows,
   as in port_sample. A volume needs two such slices.
   graphics_combiners_eight.c supplies the eight-pixel color programs.

   Screen passes can reuse texture reads across stages and filtered rows
   across groups of eight pixels. Start with port_wide_even in
   graphics_wide_passes.h for the data a pass keeps and
   graphics_pixel_lanes_passes.h for how it uses them.

   Three shortcuts preserve the single-pixel results bit for bit.

   - For n/255, multiply n by 1/256 + 1/65536 and by the remainder
     of 1/255, then add. The first product is exact, so fusing it with
     the addition gives the same result. At startup port_wide_begin
     checks all 256 bytes against division, both directly and scaled
     by 2^24. The wide path requires these checks and rounding to nearest.
   - A texel with zero weight may still be read. For these finite values,
     t + (other - t) * 0 gives t.
   - Skip the level of detail when it cannot affect the read (any_level).

   A stage whose texels no reader gives as words (5 or 6 bits a component,
   signed parts beside a border) reads each lane's by itself (APART). For a NaN
   in the level calculation, port_wide_alone uses the same inputs to read
   textures one pixel at a time. The combiners still run on groups of four.
   The plan and code checks disable this path.

   HALO2_PORT_PIXEL_WIDE selects the mode returned by port_pixel_wide_mode.
   Unset or 1 enables it (1), 0 disables it (0), and check (2) compares
   the bytes and counts of bands drawn both ways in graphics_raster.c.
   Use 4 or halves to select a form, or check4 or checkhalves to check it. */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>   /* which steps the processor has */
#endif

#include "graphics_plan.h"

#pragma STDC FP_CONTRACT OFF

static struct port_wide_register port_wide_registers[PORT_PLAN_BANDS];

typedef unsigned port_uvec __attribute__((vector_size(16)));

static int port_wide_exact;
/* 1/255 in two parts, the larger one and the rest (the first shortcut above) */
#define PORT_WIDE_MOST (1.0f / 256.0f + 1.0f / 65536.0f)
static float const port_wide_rest = (float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0));

int port_pixel_wide_mode(void)
{
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strncmp(asked, "check", 5) == 0 ? 2 : 1;
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

/* the best form this processor can take, or, WITHOUT_AVX2, the best it could
   take if it had none */
static enum port_form port_form_best(int without_avx2)
{
#if PORT_WIDE_AVX2
	unsigned a, b, c, d, low, high;
	unsigned const wide = 1u << 12 | 1u << 23 | 1u << 27 | 1u << 28;   /* FMA, POPCNT, XGETBV, AVX */
	int steps;
	if (!__get_cpuid(1, &a, &b, &c, &d))
		return PORT_FORM_FOUR;
	steps = (c & (1u << 19)) != 0;   /* SSE4.1 */
	if (!without_avx2 && (c & wide) == wide)
	{
		/* (and the system keeps the wide registers) */
		__asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
		if ((low & 6) == 6 && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 5)))
			return PORT_FORM_EIGHT;
	}
	return steps ? PORT_FORM_HALVES : PORT_FORM_FOUR;
#elif PORT_WIDE_EIGHT
	(void)without_avx2;
	return PORT_FORM_HALVES;
#else
	(void)without_avx2;
	return PORT_FORM_FOUR;
#endif
}

/* Chooses how many pixels to shade at once and how to group them on this processor.
   HALO2_PORT_PIXEL_WIDE=4 selects four pixels. halves rules out AVX2 and uses two groups of four
   if available, otherwise four pixels. The check prefix leaves the choice unchanged. */
enum port_form port_form(void)
{
	static int kept = -1;
	int form = __atomic_load_n(&kept, __ATOMIC_RELAXED);
	if (form < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		if (asked && strncmp(asked, "check", 5) == 0)
			asked += 5;
		form = asked && strcmp(asked, "4") == 0 ? PORT_FORM_FOUR : port_form_best(asked && strcmp(asked, "halves") == 0);
		__atomic_store_n(&kept, form, __ATOMIC_RELAXED);
	}
	return form;
}

/* PORT_WIDE_SMALL is 2^-24. port_wide_thrice holds a byte shuffle for each
   part, red first. It puts the part's byte of every word three times in the
   low 24 bits and zero on top. PORT_W(scaled_part) in
   graphics_pixel_lanes_flat.h says why. */
#define PORT_WIDE_SMALL (1.0f / 16777216.0f)
#define PORT_WIDE_THRICE(b) { (b) * 0x010101 | (int)0x80000000, ((b) + 4) * 0x010101 | (int)0x80000000, \
	((b) + 8) * 0x010101 | (int)0x80000000, ((b) + 12) * 0x010101 | (int)0x80000000 }
static port_ivec const port_wide_thrice_of[4] = { PORT_WIDE_THRICE(2), PORT_WIDE_THRICE(1), PORT_WIDE_THRICE(0),
	PORT_WIDE_THRICE(3) };
#define port_wide_thrice ((__m128i const *)(void const *)port_wide_thrice_of)

/* Divides four bytes (one per lane, 0 to 255) by 255. port_wide_begin checks
   that every result has the bits of the division. */
static inline __attribute__((always_inline)) port_vec port_wide_part(port_ivec bytes)
{
	port_vec n = (port_vec)_mm_cvtepi32_ps((__m128i)bytes);
	return n * port_vsplat(PORT_WIDE_MOST) + n * port_vsplat(port_wide_rest);
}

/* a swizzled coordinate's low bits (12 at most) spread to the even ones */
static uint32_t port_wide_spread[4096];

__attribute__((constructor)) static void port_wide_begin(void)
{
	int i, ok = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 4096; i++)
		port_wide_spread[i] = (uint32_t)port_spread_bits((DWORD)i);
	for (i = 0; i < 256; i += 4)
	{
		port_vec v = port_wide_part((port_ivec){ i, i + 1, i + 2, i + 3 });
		int k;
		for (k = 0; k < 4; k++)
		{
			float a = v[k], b = (float)(i + k) / 255.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
			/* the same, 2^24 times over, from the byte three times over (the
			   sum has at most 48 bits: a double's) */
			a = (float)((double)((i + k) * 0x010101) * (1.0 + 1.0 / 16777216.0));
			b *= 16777216.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
		}
	}
	port_wide_exact = ok;
}

#include "graphics_wide_texels.h"

/* what a texture stage's register gets at every pixel of a draw (PORT_W(texture)) */
enum port_stage_gets
{
	PORT_GETS_NOTHING,      /* the stage is off, or PORT_W(dots) sees to it */
	PORT_GETS_ONE_COLOR,   /* the same everywhere */
	PORT_GETS_PLACE,        /* its own coordinates */
	PORT_GETS_FLAT,         /* a flat texture's texels at them, */
	PORT_GETS_VOLUME,       /* a volume's, */
	PORT_GETS_CUBE,         /* a cube map's, */
	PORT_GETS_SHADOW        /* or what a depth map's compare says */
};

/* a stage's reads in one band, as every reader is handed them (aligned so that a stage's place is one shift away) */
struct __attribute__((aligned(32))) port_wide_read
{
	struct port_pixel_state const *state;
	struct port_plan_texture const *texture;
	struct port_sampler const *sampler;
	struct port_wide_tile *tiles;            /* the stage's two */
	float const *color;                      /* the parts of its one color */
	DWORD stage;
	enum port_stage_gets gets;
	DWORD zero_bits;                         /* the bits of a texel that have to be zero (the band's ZERO_TESTS) */
};

/* What a band's groups of pixels share, on cache lines of its own: each stage's reads, set as the draw
   begins (port_wide_band_begin), and the levels of detail, a vector a stage and three more for its several
   reads (PORT_PIXEL_LEVELS), in the lanes of the form in use. Those that hold all over a triangle are set as
   it begins (port_wide_triangle_begin); the stages in VARIES have theirs worked out at each group, from
   PLANES. LIKE: one more than an earlier stage whose levels a stage shares there, or 0. */
struct __attribute__((aligned(64))) port_wide_band
{
	float levels[PORT_PIXEL_LEVELS * PORT_WIDE_MOST_LANES];
	struct port_wide_read reads[PORT_TEXTURE_STAGES];
	struct port_lod_planes const *planes;
	unsigned varies;
	/* A bit for each stage. zero_tests has the flat stages whose texels can tell before they are filtered that the draw
	   leaves the pixels as they are. dark_stages has those that told it of the last group, which the next one asks first;
	   none if it is not known. */
	unsigned zero_tests, dark_stages;
	unsigned char like[PORT_TEXTURE_STAGES];
};
static struct port_wide_band port_wide_bands[PORT_PLAN_BANDS];

/* Marks the stages whose texture is one color in plan->alike and saves
   their colors for the combiners. They need no coordinates, level of
   detail or texture reads.

   A stage is constant for the draw if every level is cached and every
   texel in every level has the same color. Filtering that color with
   itself gives it back exactly. port_raster_alike_holds checks each
   triangle's coordinates before the rasteriser relies on this.
   The game binds a small white, black or gray texture when a program
   asks for a texture the material lacks.

   HALO2_PORT_PIXEL_ALIKE=0 disables this shortcut. */
static int port_pixel_alike_value = -1;

void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level;
	if (port_pixel_alike_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_ALIKE");
		port_pixel_alike_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_alike_value || plan->wide != PORT_WIDE_PLAIN)
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], levels = state->samplers[stage].mip_levels;
		struct port_plan_texture const *t = &plan->textures[stage];
		uint32_t word = 0;
		if (state->texture_modes[stage] != PORT_MODE_FLAT || !state->samplers[stage].on || (t->flat != PORT_FLAT_BLOCKS && t->flat != PORT_FLAT_SWIZZLED) ||
			!levels)
			continue;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		for (level = 0; level < levels; level++)
		{
			struct port_kept_level const *kept = __atomic_load_n(&t->level[level].kept, __ATOMIC_ACQUIRE);
			/* (A band may never read the levels after one of one color,
			   so ask for them here.) */
			if (!kept && level)
				kept = port_kept_ask(&t->level[level], 0);
			if (!kept || kept == port_kept_none || !kept->alike || (level && kept->texels[0] != word))
				break;
			word = kept->texels[0];
			/* (No band will read this level, so mark it as seen here, as a read would.) */
			__atomic_store_n(&((struct port_kept_level *)kept)->seen, __atomic_load_n(&port_kept_beats, __ATOMIC_RELAXED),
				__ATOMIC_RELAXED);
		}
		if (level < levels)
			continue;
		plan->alike |= 1u << stage;
		port_word_color(word, plan->alike_value[stage]);
		if (t->alpha_one)
			plan->alike_value[stage][3] = 1.0f;
	}
}

unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan)
{
	return plan->alike;
}

/* whether to keep a triangle's planes for cube maps and dot-product
   reads (port_lod_planes' NEEDS) */
int port_pixel_plan_points(struct port_pixel_plan const *plan)
{
	return plan->points || plan->cube_lods;
}

/* Builds a swizzled volume's levels and offset tables and selects its reader, leaving t->fetch_volume NULL
   for per-pixel reads. Each table holds one coordinate's bits in their swizzled positions. Setting the other
   bits before adding one lets the carry skip them. The three entries OR together to give the texel offset. */
static void port_wide_volume_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD levels)
{
	unsigned used[3] = { 0, 0, 0 };
	DWORD level;
	t->fetch_volume = NULL;
	/* (no volume of the game has signed parts) */
	if (!s->on || !s->swizzled || !s->volume || !levels || t->signs)
		return;
	for (level = 0; level < levels; level++)
	{
		struct port_plan_level *l = &t->level[level];
		uint32_t places[3] = { 0, 0, 0 };
		DWORD sizes[3], bits[3], bit, i;
		unsigned out = 0, k;
		port_plan_level_of(l, s, level);
		sizes[0] = l->s.width;
		sizes[1] = l->s.height;
		sizes[2] = l->s.depth;
		for (k = 0; k < 3; k++)
		{
			if (!sizes[k] || used[k] + sizes[k] > PORT_WIDE_VOLUME)
				return;
			bits[k] = port_size_bits(sizes[k]);
		}
		if (bits[0] + bits[1] + bits[2] > 30 || l->s.kind != s->kind)
			return;
		for (bit = 0; bit < bits[0] || bit < bits[1] || bit < bits[2]; bit++)
			for (k = 0; k < 3; k++)
				if (bit < bits[k])
					places[k] |= 1u << out++;
		for (k = 0; k < 3; k++)
		{
			uint32_t *table = t->volume[k] + used[k], next = 0;
			for (i = 0; i < sizes[k]; i++)
			{
				table[i] = next;
				next = ((next | ~places[k]) + 1) & places[k];
			}
			l->volume_at[k] = (unsigned short)used[k];
			used[k] += sizes[k];
		}
	}
	switch (port_wide_kind(s->kind))
	{
#define PORT_WIDE_VOLUME_READER(name, format) case format: t->fetch_volume = port_wide_slices_##name; break;
	PORT_WIDE_FORMATS(PORT_WIDE_VOLUME_READER)
#undef PORT_WIDE_VOLUME_READER
#undef PORT_WIDE_FORMATS
	default: break;
	}
}

/* Address mode 2 reflects the texture at each edge (port_address). */
#define PORT_ADDRESS_MIRROR 2

/* Flags in port_plan_texture.edges. The values must stay as they are:
   graphics_pixel_lanes_reads.h tests 4 as a number and finds the border bits
   by shifting (by the axis for u and v, by 3 for w). */
enum
{
	PORT_EDGE_BORDER_U = 1,
	PORT_EDGE_BORDER_V = 2,
	PORT_EDGE_PER_LANE = 4,
	PORT_EDGE_BORDER_W = 8
};

/* Mirror and wrap without a power-of-two mask need port_wide_edges for each affected lane. */
static inline __attribute__((always_inline)) _Bool port_edge_per_lane(DWORD mode, DWORD mask)
{
	return mode == PORT_ADDRESS_MIRROR || (mode == D3DTADDRESS_WRAP && mask == ~(DWORD)0);
}

/* Return the edge handling this level needs beyond clamping or wrapping with a mask. */
static int port_wide_edges_of(struct port_plan_level const *l, int volume)
{
	struct port_sampler const *s = &l->s;
	if (port_edge_per_lane(s->address_u, l->wrap_u) || port_edge_per_lane(s->address_v, l->wrap_v) ||
		(volume && port_edge_per_lane(s->address_w, (DWORD)l->limits_and_wrap_w[3])))
		return PORT_EDGE_PER_LANE;
	return (s->address_u == D3DTADDRESS_BORDER ? PORT_EDGE_BORDER_U : 0) |
		(s->address_v == D3DTADDRESS_BORDER ? PORT_EDGE_BORDER_V : 0) |
		(volume && s->address_w == D3DTADDRESS_BORDER ? PORT_EDGE_BORDER_W : 0);
}

/* Returns how many of a texel's parts, from red on, equal its red: 4, 3 (not
   the alpha) or 0 (they differ). GREY is that count by the format alone.
   Where BORDERS is set, the border's color WORD may stand for a texel, so
   the count must hold for it too. */
static int port_wide_grey_of(int grey, int borders, DWORD word)
{
	DWORD red = (word >> 16) & 0xff;
	if (borders && grey == 4 && word >> 24 != red)
		grey = 3;
	return borders && (word & 0xffffff) != red * 0x010101u ? 0 : grey;
}

/* Returns a safe upper bound on rho, the squared change in texels per pixel, for skipping the minification
   test. Unless minification is forced, it starts when 0.5 * log2(rho) + B > 0 for nonzero bias B or when
   rho > 1 for zero bias. The bound allows for rounding in the logarithm and is zero when no bound is used. */
static float port_plan_near_most(float const numbers[8])
{
	/* port_stage_lod_numbers in graphics_pixel.c supplies these values. */
	float const bias = numbers[2];
	int const force_minification = numbers[6] > 0.5f;
	if (force_minification || !(bias > -16.0f && bias < 16.0f))
		return 0.0f;
	return bias == 0.0f ? 0.998f : 0.99f * powf(2.0f, -2.0f * bias);
}

static enum port_stage_gets port_wide_gets_of(struct port_pixel_plan const *plan, DWORD stage, DWORD mode)
{
	struct port_plan_texture const *t = &plan->textures[stage];
	if (mode == PORT_MODE_COORDINATES)
		return PORT_GETS_PLACE;
	if (mode > PORT_MODE_COORDINATES)
		return PORT_GETS_NOTHING;
	if (t->shadow)
		return PORT_GETS_SHADOW;
	if (!port_wide_reads(t))
		return PORT_GETS_NOTHING;
	if (plan->alike >> stage & 1)
		return PORT_GETS_ONE_COLOR;
	return mode == PORT_MODE_FLAT ? PORT_GETS_FLAT : mode == PORT_MODE_VOLUME ? PORT_GETS_VOLUME : PORT_GETS_CUBE;
}

/* the bits of a texel's word that hold PARTS */
static uint32_t port_wide_bits_of(unsigned parts)
{
	return (parts & 1 ? 0xff0000u : 0) | (parts & 2 ? 0xff00u : 0) | (parts & 4 ? 0xffu : 0) | (parts & 8 ? 0xff000000u : 0);
}

/* Sets up each texture reader for a band's draw.
   zero_tests marks the flat stages available for testing texels before
   filtering. The test can use one or two stages to show that a group's
   colors stay unchanged. dark_stages starts empty because the band
   has no result from a previous group in this draw.
   Before reusing a decoded block, the reader checks the texture's bytes
   and format because either may change between draws.
   A stage with one color keeps it in the eight-pixel registers for the
   whole draw. The eight-pixel programs leave those registers alone. */
void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state)
{
	struct port_wide_band *b = &port_wide_bands[band];
	DWORD u;
	int part, lane;
	if (!plan->wide)
		return;
	b->zero_tests = b->dark_stages = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u];
		struct port_wide_read *r = &b->reads[stage];
		r->state = state;
		r->texture = &plan->textures[stage];
		r->sampler = &state->samplers[stage];
		r->tiles = port_wide_tiles[band][stage];
		r->tiles[0].level = r->tiles[1].level = NULL;
		r->color = plan->alike_value[stage];
		r->stage = stage;
		r->gets = port_wide_gets_of(plan, stage, state->texture_modes[stage]);
		r->zero_bits = port_wide_bits_of(plan->dark_parts[stage] ? plan->dark_parts[stage] :
			(unsigned)r->texture->held & PORT_PARTS_RGB);
		if (port_pixel_plan_dark_texels(plan) && r->gets == PORT_GETS_FLAT && r->texture->flat)
			b->zero_tests |= 1u << stage;
		for (part = 0; part < 4 && r->gets == PORT_GETS_ONE_COLOR; part++)
			for (lane = 0; lane < PORT_WIDE_MOST_LANES; lane++)
				port_wide_registers[band].s[PORT_REG_T0 + stage][part][lane] = r->color[part];
	}
}

unsigned port_wide_dark_stages(unsigned band)
{
	return port_wide_bands[band].dark_stages;
}

/* Copies VALUE into every lane of vector WHICH in the band's level array.
   The copy preserves the bits of a floating-point level or an integer read count. */
static void port_wide_level_put(struct port_wide_band *b, DWORD which, void const *value)
{
	unsigned const lanes = port_form() == PORT_FORM_FOUR ? 4 : 8;
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
		memcpy(&b->levels[which * lanes + lane], value, sizeof(b->levels[0]));
}

/* Sets a band up for a triangle. A level that holds all over it is put in the lanes here: STATE's (port_pixel_triangle), or
   level 0 for a cube map. The other stages are marked in VARIES, and their levels are worked out at each group from PLANES,
   which is NULL where there are none. A flat stage takes its varying levels from an earlier stage (LIKE) if both have the same
   settings and the same planes for u and v. */
void port_wide_triangle_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes)
{
	struct port_wide_band *b = &port_wide_bands[band];
	unsigned const varies = !planes ? 0 : planes->stages |
		(plan->cube_lods & planes->needs & ~(planes->needs >> PORT_LOD_NEAR_CUBES));
	float const first = 0.0f;
	int32_t const one_read = 1;
	DWORD u;
	b->planes = planes;
	b->varies = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *t = &plan->textures[stage];
		int const like = t->like - 1;
		if ((varies >> stage & 1) && !t->any_level)
		{
			b->varies |= 1u << stage;
			b->like[stage] = like >= 0 && (planes->stages >> like & 1) &&
				memcmp(planes->p[like], planes->p[stage], 2 * sizeof(planes->p[stage][0])) == 0 ? (unsigned char)t->like : 0;
			continue;
		}
		/* (where only level 0 is read and both filters agree, it is 0 even past it: port_level_free keeps such
		   a read, a cube map's too, out of the counts) */
		port_wide_level_put(b, stage, (varies >> stage & 1) || mode == PORT_MODE_CUBE ? &first : &state->lods[stage]);
		if (t->most > 1)
			port_wide_level_put(b, PORT_PIXEL_SPREAD(stage), &one_read);
	}
}

/* Returns the parts of T->PARTS that a read has to work out: not an alpha
   that is always 1, and not the parts that copy the red (GREY). A bit each:
   red 1, green 2, blue 4, alpha 8. */
int port_wide_own(struct port_plan_texture const *t)
{
	return t->parts & ~(t->alpha_one ? 8 : 0) & ~(t->grey == 4 ? 14 : t->grey == 3 ? 6 : 0);
}

/* whether the lanes may read the stage's depth map side by side, and the
   masks of its places */
static int port_wide_shadow_of(struct port_plan_texture *t, struct port_sampler const *s)
{
	int side;
	/* a map in rows, its coordinates in texels, as the game makes them */
	if (!s->linear || s->cube || s->bytes != 4 || s->width < 2 || s->height < 2 || s->width > 0x10000 ||
		s->height > 0x10000 || s->shadow_function == PORT_SHADOW_RAW)
		return 0;
	for (side = 0; side < 2; side++)
	{
		DWORD mode = side ? s->address_v : s->address_u, size = side ? s->height : s->width;
		if (mode == PORT_ADDRESS_MIRROR || (mode == D3DTADDRESS_WRAP && (size & (size - 1))))
			return 0;
		t->shadow_wrap[side] = mode == D3DTADDRESS_WRAP ? (int)size - 1 : -1;
	}
	return 1;
}

/* Marks in FED the parts of an earlier stage's texel that the dot product of
   STAGE takes: the three colors, and the alpha where its mapping reads it. */
static void port_wide_feeds(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	plan->textures[state->input_textures[stage]].fed |= port_dot_mapping_takes_alpha(state->dot_mappings[stage]) ? 15 : 7;
}

/* Returns the parts of a texel of S that are signed numbers (SIGNS), a bit each: red 1, green 2,
   blue 4, alpha 8. Only a pair has any. Its kind is PORT_TEXEL_PAIR plus the color sign's four
   bits, where the alpha's is the lowest, then the red's, the green's and the blue's. */
static int port_wide_signs_of(struct port_sampler const *s)
{
	int const bits = port_wide_kind(s->kind) == PORT_TEXEL_PAIR ? s->kind - PORT_TEXEL_PAIR : 0;
	return bits >> 1 | (bits & 1) << 3;
}

/* Chooses the reader that gives a stage's texels as words. Sets FETCH,
   FETCH_VOLUME or SHADOW where there is one, and EDGES to what the levels
   ask for. For a depth map it sets GREY too. One reader serves every level,
   so FETCH is NULL where a level is read another way than the first. */
static void port_wide_fetches_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD mode, int borders)
{
	DWORD const levels = s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
	DWORD level, face;
	if (t->fast)
	{
		t->fetch = port_wide_fetch_of(t->level[0].read, t->level[0].s.kind);
		for (level = 0; level < levels; level++)
		{
			t->edges |= port_wide_edges_of(&t->level[level], 0);
			if (t->level[level].read != t->level[0].read)
				t->fetch = NULL;
		}
	}
	else if (t->cube_fast)
	{
		t->fetch = port_wide_fetch_of(t->faces[0][0].read, t->faces[0][0].s.kind);
		for (face = 0; face < 6; face++)
			for (level = 0; level < levels; level++)
			{
				t->edges |= port_wide_edges_of(&t->faces[face][level], 0);
				if (t->faces[face][level].read != t->faces[0][0].read)
					t->fetch = NULL;
			}
	}
	else if ((mode == PORT_MODE_FLAT || mode == PORT_MODE_VOLUME) && s->kind == PORT_TEXEL_DEPTH24)
	{
		t->shadow = port_wide_shadow_of(t, s);
		/* (the answer is one number, but past an edge with a border it is the
		   border's: often black with an alpha of 1) */
		if (t->shadow)
			t->grey = port_wide_grey_of(4, borders, s->border);
	}
	else if (mode == PORT_MODE_VOLUME)
	{
		port_wide_volume_of(t, s, levels);
		for (level = 0; level < levels; level++)
			t->edges |= port_wide_edges_of(&t->level[level], 1);
	}
}

/* which of port_wide8_flat's reads a stage takes (FLAT) */
static enum port_flat_read port_wide_flat_of(struct port_plan_texture const *t, struct port_sampler const *s, DWORD mode)
{
	int read;
	if (!t->fetch || t->edges)
		return PORT_FLAT_NONE;
	read = port_pixel_mode_reads_flat(mode) ? t->level[0].read : t->faces[0][0].read;
	if (read == PORT_PLAN_READ_BLOCKS)
		return PORT_FLAT_BLOCKS;
	if (read == PORT_PLAN_READ_SWIZZLED && (s->kind == PORT_TEXEL_ARGB8888 || s->kind == PORT_TEXEL_XRGB8888 ||
		s->kind == PORT_TEXEL_Y8 || (s->kind == PORT_TEXEL_P8 && s->palette)))
		return PORT_FLAT_SWIZZLED;
	if (read == PORT_PLAN_READ_SWIZZLED && port_wide_kind(s->kind) == PORT_TEXEL_PAIR)
		return PORT_FLAT_PAIRS;
	return t->rows_words ? PORT_FLAT_ROWS : PORT_FLAT_NONE;
}

/* Chooses how a stage that sets its register reads texels during wide shading.
   Returns 1 if the stage can take part, even if it reads each lane separately.
   Returns 0 if the whole draw must run one pixel at a time. */
static int port_wide_texture_of(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	struct port_plan_texture *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD const mode = state->texture_modes[stage];
	int const borders = s->address_u == D3DTADDRESS_BORDER || s->address_v == D3DTADDRESS_BORDER ||
		(mode == PORT_MODE_VOLUME && s->address_w == D3DTADDRESS_BORDER);
	t->fetch = NULL;
	t->fetch_volume = NULL;
	t->apart = 0;
	t->shadow = 0;
	t->flat = PORT_FLAT_NONE;
	t->together = t->most > 1 && port_pixel_spread_together();
	t->parts = t->held = 15;
	t->edges = 0;
	t->any_level = port_level_free(s) && t->most < 2;
	if (mode > PORT_MODE_BUMP && s->on && !t->any_level)
		plan->points = 1;
	if (!s->on)
	{
		/* a stage that is off: its register stays 0 */
		plan->wide_zero |= 1u << (PORT_REG_T0 + stage);
		return 1;
	}
	t->alpha_one = (s->kind == PORT_TEXEL_XRGB8888 || s->kind == PORT_TEXEL_Y8) && !borders;
	t->grey = port_wide_grey_of(s->kind == PORT_TEXEL_Y8 || s->kind == PORT_TEXEL_A8Y8 || s->kind == PORT_TEXEL_A8 ? 3 :
		s->kind == PORT_TEXEL_AY8 ? 4 : 0, borders, s->border);
	/* (its alpha, or the part that is its alpha, is looked at whatever the
	   program reads) */
	if (plan->kill >> stage & 1)
		t->fed |= t->grey == 4 ? 1 : 8;
	t->signs = port_wide_signs_of(s);
	port_wide_fetches_of(t, s, mode, borders);
	/* (a border's colour has no signed parts, so it cannot stand among such texels) */
	if (t->signs && borders)
		t->fetch = NULL;
	t->apart = (t->fast || t->cube_fast) && !t->fetch;
	t->rows_words = PORT_ROWS_NONE;
	if (port_pixel_mode_reads_flat(mode) && t->level[0].read == PORT_PLAN_READ_ROWS && !(t->edges & PORT_EDGE_PER_LANE))
		t->rows_words = s->kind == PORT_TEXEL_ARGB8888 ? PORT_ROWS_ALPHA :
			s->kind == PORT_TEXEL_XRGB8888 ? PORT_ROWS_OPAQUE : PORT_ROWS_NONE;
	t->own = port_wide_own(t);
	t->flat = port_wide_flat_of(t, s, mode);
	return port_wide_reads(t) || t->shadow;
}

/* the flat stages that can share an earlier one's level of detail if
   their coordinate planes match (LIKE) */
static void port_wide_like_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->like = 0;
		if (state->texture_modes[stage] == PORT_MODE_FLAT && !t->any_level)
			for (i = 0; i < stage && !t->like; i++)
				if (state->texture_modes[i] == PORT_MODE_FLAT && !plan->textures[i].any_level && plan->textures[i].most == t->most &&
					memcmp(plan->textures[i].numbers, t->numbers, sizeof(t->numbers)) == 0)
					t->like = (int)i + 1;
	}
}

/* Chooses how to shade this draw's spans and records the inputs for wide shading in plan->wide_reads when enabled.
   A stage can read its lanes separately and still use wide shading.
   If port_wide_texture_of returns 0, the whole draw runs one pixel at a time. */
void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u;
	int dots = 0;
	unsigned reads = 0, registers;
	plan->wide = PORT_WIDE_NONE;
	if (!port_pixel_wide_mode() || !port_wide_exact || !plan->spans || !plan->nearest ||
		(_mm_getcsr() & 0x6000) || plan->check || plan->code_check)
		return;
	plan->wide = PORT_WIDE_PLAIN;
	plan->points = 0;
	plan->wide_zero = 0xfu << PORT_REG_T0;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		plan->textures[u].fed = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture *t = &plan->textures[stage];
		if (mode != PORT_MODE_FLAT || state->samplers[stage].kind == PORT_TEXEL_DEPTH24)
			reads |= PORT_WIDE_READS_R << stage;
		/* the water's mode and a dot product read the texel of a stage before
		   it: the green and the blue, or a vector (two for PORT_MODE_DOT_CUBE,
		   which takes stage 3's too) */
		if (mode > PORT_MODE_COORDINATES)
			dots = 1;
		if (mode == PORT_MODE_BUMP)
			plan->textures[state->input_textures[stage]].fed |= 6;
		else if (mode > PORT_MODE_COORDINATES)
		{
			port_wide_feeds(plan, state, stage);
			if (mode == PORT_MODE_DOT_CUBE)
			{
				port_wide_feeds(plan, state, 3);
				reads |= PORT_WIDE_READS_R << 3;
			}
		}
		t->near_most = port_plan_near_most(t->numbers);
		/* (several reads from a texel a pixel on, whatever the bias) */
		if (t->most > 1 && t->near_most > 0.998f)
			t->near_most = 0.998f;
		/* (a dot product alone reads no texel, so it needs no level, and
		   sets no register: it stays 0) */
		if (mode == PORT_MODE_DOT)
		{
			t->any_level = 1;
			continue;
		}
		plan->wide_zero &= ~(1u << (PORT_REG_T0 + stage));
		if (mode != PORT_MODE_COORDINATES && !port_wide_texture_of(plan, state, stage))
		{
			plan->wide = PORT_WIDE_NONE;
			return;
		}
	}
	port_wide_like_of(plan, state);
	if (dots)
		plan->wide = PORT_WIDE_FED;
	registers = port_plan_registers_of(plan);
	if (registers & (1u << PORT_REG_V0))
		reads |= PORT_WIDE_READS_V0;
	if (plan->needs_sum || (registers & (1u << PORT_REG_V1)))
		reads |= PORT_WIDE_READS_V1;
	plan->wide_reads = reads;
}

/* what graphics_raster.c asks a draw's plan: 0 when its spans do not go side
   by side, else the inputs they read (PORT_WIDE_READS_...; the first bit
   always) */
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan)
{
	return plan->wide ? 1u | plan->wide_reads : 0;
}

/* Makes a draw go one pixel at a time (graphics_raster.c's port_raster_plan_own
   asks for it). Also makes the plan's four-pixel code if it has none: a plan
   with a program for eight pixels may have been begun without it. */
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan)
{
	plan->wide = PORT_WIDE_NONE;
	if (!plan->code)
		port_plan_code_of(plan);
}

/* Reads a span's textures one pixel at a time, then runs the combiners on its
   pixels together. IN holds PORT_W(span)'s 25 inputs, a vector each: two
   colors of four parts, four stages' coordinates of four parts, and the fog.
   OUT gets red, green, blue and alpha. A pixel that a texel's alpha kills has
   PORT_PIXEL_LEFT_OUT for alpha. */
static __attribute__((noinline)) void port_wide_alone(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const columns[PORT_SPAN], long row,
	port_vec const *in, port_vec out[4])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	float __attribute__((aligned(16))) shaded[PORT_SPAN][4];
	port_vec turned[4];
	long places[PORT_SPAN];
	unsigned lane;
	DWORD stage;
	int part;
	port_span_turn(&in[0], turned);
	memcpy(w->diffuse, turned, sizeof(turned));
	port_span_turn(&in[4], turned);
	memcpy(w->specular, turned, sizeof(turned));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_span_turn(&in[8 + 4 * stage], turned);
		for (lane = 0; lane < PORT_SPAN; lane++)
			memcpy(w->texture[lane][stage], &turned[lane], sizeof(turned[lane]));
	}
	memcpy(w->fog, &in[24], sizeof(w->fog));
	for (lane = 0; lane < PORT_SPAN; lane++)
		places[lane] = columns[lane];
	if (planes)
	{
		port_pixel_plan_lods_triangle(plan, band, planes);
		port_pixel_plan_span_lods(plan, band, lanes, state, planes, places, row);
	}
	else
		for (lane = 0; lane < lanes; lane++)
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
	port_pixel_plan_span_shade(plan, band, lanes, state, shaded);

	/* Mark pixels killed by a texture's alpha. Several stages may kill
	   the same pixel, so subtract it from the shaded count only once. */
	for (stage = 0; plan->kill >> stage; stage++)
		for (lane = 0; lane < lanes && (plan->kill >> stage & 1); lane++)
			if (port_plan_bands[band].span_in[3 + stage][lane][3] < PORT_ALPHA_KILLED &&
				port_plan_bands[band].span_in[3 + stage][lane][3] >= -PORT_ALPHA_KILLED)
			{
				uint32_t const mark = PORT_PIXEL_LEFT_OUT;
				uint32_t was;
				memcpy(&was, &shaded[lane][3], sizeof(was));
				state->counts->shaded -= was != mark;
				memcpy(&shaded[lane][3], &mark, sizeof(mark));
			}
	for (part = 0; part < 4; part++)
		turned[part] = port_vload(shaded[part]);
	port_span_turn(turned, out);
}

#if PORT_WIDE_EIGHT
#include "graphics_wide_passes.h"
#endif

#define PORT_WIDE_LANES 4
#include "graphics_pixel_lanes.h"
#undef PORT_WIDE_LANES
#define PORT_WIDE_LANES 8
#if PORT_WIDE_AVX2
PORT_BUILT_FOR("avx2,fma,popcnt")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#endif
#if PORT_WIDE_EIGHT
#define PORT_WIDE_HALVES
PORT_BUILT_FOR("sse4.1")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#undef PORT_WIDE_HALVES
#endif
#undef PORT_WIDE_LANES
