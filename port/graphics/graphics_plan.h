/* port/graphics/graphics_plan.h defines the data and operations shared by the
   software renderer's pixel stage and the texture decoder.

   Start with struct port_pixel_plan. It holds the work done once per draw.
   Follow stages for the color program and textures for the texture reads.
   See struct port_plan_band for the registers and checks each drawing
   thread keeps for its band.

   The files that use these definitions include

     graphics_pixel.c       a draw's state, and a pixel's texture stages, tests and
                            blend step by step, one pixel at a time: the plain
                            way, which every shorter one is held against; with
     graphics_samplers.c    a stage's texture and its states made one record,
     graphics_texel_reads.c   its texels and filtered reads, one place at a time, and
     graphics_pixel_colors.c   the color program, one pixel at a time
     graphics_plan.c        what is worked out once a draw; its head names the
                            files that take a draw's pixels through it
     graphics_wide.c        a draw's pixels four or eight side by side
     graphics_combiners.c   a draw's color program as machine code for four
                            pixels, and
     graphics_combiners_eight.c  for eight, as code or as a list of steps
     graphics_kept.c        textures' levels kept worked out
     graphics_texels.c      a whole level as bytes, for the graphics card */

#ifndef PORT_GRAPHICS_PLAN_H
#define PORT_GRAPHICS_PLAN_H

#include "graphics_stages.h"

/* ---- a stage's texture and its texels (graphics_samplers.c, graphics_texel_reads.c) ---- */

/* how a format's texel is read: the bytes it takes (or the block kind) and
   its channels */
enum port_texel_kind
{
	PORT_TEXEL_NONE,
	PORT_TEXEL_ARGB8888,   /* 0x06, 0x12: a word, alpha on top */
	PORT_TEXEL_XRGB8888,   /* 0x07, 0x1e: the same, alpha 1 */
	PORT_TEXEL_ARGB4444,   /* 0x04, 0x1d (the font) */
	PORT_TEXEL_ARGB1555,   /* 0x02, 0x10 */
	PORT_TEXEL_XRGB1555,   /* 0x03, 0x1c */
	PORT_TEXEL_RGB565,     /* 0x05, 0x11 */
	PORT_TEXEL_Y8,         /* 0x00, 0x13: a gray, alpha 1 */
	PORT_TEXEL_AY8,        /* 0x01, 0x1b: a gray that is the alpha too */
	PORT_TEXEL_A8,         /* 0x19, 0x1f: an alpha alone (white) */
	PORT_TEXEL_A8Y8,       /* 0x1a, 0x20: alpha above a gray */
	PORT_TEXEL_P8,         /* 0x0b: an index into the stage's palette */
	PORT_TEXEL_DEPTH24,    /* 0x2e: a 24-bit depth above the stencil byte, read through the
	                          shadow compare (port_shadow_test). PORT_SHADOW_RAW gives the depth itself. */
	PORT_TEXEL_PAIR,       /* 0x28, 0x17: two bytes, the low one the red and the blue, the high one the
	                          green and the alpha; and the 15 kinds after it: some of the parts signed numbers
	                          (D3DTSS_COLORSIGN's top four bits, the alpha's the lowest, then the red's, the
	                          green's and the blue's) */
	PORT_TEXEL_DXT1 = PORT_TEXEL_PAIR + 16,   /* 0x0c: 4 x 4 blocks of 8 bytes */
	PORT_TEXEL_DXT3,       /* 0x0e: 4 x 4 blocks of 16 bytes, explicit alpha */
	PORT_TEXEL_DXT5        /* 0x0f: 4 x 4 blocks of 16 bytes, interpolated alpha */
};

/* a channel of n + 1 steps to its value */
extern float port_over_255[256], port_over_63[64], port_over_31[32], port_over_15[16];

/* a number's low 16 bits spread to the even bits */
static inline DWORD port_spread_bits(DWORD v)
{
	v &= 0xffffu;
	v = (v | (v << 8)) & 0x00ff00ffu;
	v = (v | (v << 4)) & 0x0f0f0f0fu;
	v = (v | (v << 2)) & 0x33333333u;
	v = (v | (v << 1)) & 0x55555555u;
	return v;
}

/* the bits a size needs: the smallest b with 1 << b at or above it */
static inline DWORD port_size_bits(DWORD size)
{
	return size <= 1 ? 0 : 32 - (DWORD)__builtin_clz(size - 1);
}

/* a color word (alpha, red, green, blue from the top byte) to the four
   parts, red first */
static inline __attribute__((always_inline)) void port_word_color(DWORD word, float out[4])
{
	out[0] = port_over_255[(word >> 16) & 0xff];
	out[1] = port_over_255[(word >> 8) & 0xff];
	out[2] = port_over_255[word & 0xff];
	out[3] = port_over_255[word >> 24];
}

/* a 16-bit 5-6-5 color to 8-bit parts (the top bits repeated below) */
static inline void port_565(unsigned value, unsigned rgb[3])
{
	unsigned r = (value >> 11) & 31, g = (value >> 5) & 63, b = value & 31;
	rgb[0] = (r << 3) | (r >> 2);
	rgb[1] = (g << 2) | (g >> 4);
	rgb[2] = (b << 3) | (b >> 2);
}

/* a whole texel coordinate through the stage's address mode; 0 when it
   lands on the border */
static inline int port_address(DWORD mode, long i, DWORD size, DWORD *out)
{
	long n = (long)size;
	/* a coordinate inside the level is itself in every mode below (wrap's
	   remainder, mirror's, the border's and the clamp's all leave it); wrap
	   on a size that is a power of two keeps the low bits (the same as the
	   remainder made positive) */
	if (i >= 0 && i < n)
	{
		*out = (DWORD)i;
		return 1;
	}
	if (mode == D3DTADDRESS_WRAP && n > 0 && (n & (n - 1)) == 0)
	{
		*out = (DWORD)(i & (n - 1));
		return 1;
	}
	switch (mode)
	{
	case D3DTADDRESS_WRAP:
		i %= n;
		if (i < 0)
			i += n;
		break;
	case 2: /* mirror */
	{
		long period = 2 * n;
		i %= period;
		if (i < 0)
			i += period;
		if (i >= n)
			i = period - 1 - i;
		break;
	}
	case D3DTADDRESS_BORDER:
		return 0;
	default: /* clamp (3), and any other */
		if (i < 0)
			i = 0;
		if (i >= n)
			i = n - 1;
		break;
	}
	*out = (DWORD)i;
	return 1;
}

/* Return the whole part of a texel coordinate as a long.
   Use the processor's signed 32-bit conversion rule. A value outside
   that range, a NaN or an infinity gives -2147483648. A vertex program
   can produce such coordinates. The address mode then brings the
   coordinate into the level or sends it to the border. */
static inline __attribute__((always_inline)) long port_texel_whole(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (long)value : -2147483647L - 1;
}

/* below LOW gives LOW, else above HIGH gives HIGH, else the value (NaN
   stays as it is). Two steps, each a single minimum or
   maximum on the host (HIGH where it is below the value, else the value;
   then LOW where it is above that): right for every input, NaN
   and either zero included, as long as LOW is at or below HIGH, as every
   caller passes it */
static inline __attribute__((always_inline)) float port_clamp(float value, float low, float high)
{
	float kept = high < value ? high : value;
	return low > kept ? low : kept;
}

/* Select A where the lane mask is all ones and B where it is zero. */
static inline __attribute__((always_inline)) port_vec port_vselect(port_ivec take, port_vec a, port_vec b)
{
	return (port_vec)((take & (port_ivec)a) | (~take & (port_ivec)b));
}

/* port_clamp on each part, in its two steps (each a choice by one
   comparison, which the compiler can make one packed minimum or maximum
   where the host has them; plain vector code, so no instruction set is
   asked for) */
static inline __attribute__((always_inline)) port_vec port_vclamp(port_vec v, float low, float high)
{
	port_vec lo = port_vsplat(low), hi = port_vsplat(high), kept;
	kept = port_vselect(hi < v, hi, v);
	return port_vselect(lo > kept, lo, kept);
}

static inline int port_compare(DWORD function, DWORD value, DWORD reference)
{
	switch (function)
	{
	case 0x200: return 0;                       /* never */
	case 0x201: return value < reference;       /* less */
	case D3DCMP_EQUAL: return value == reference;
	case D3DCMP_LESSEQUAL: return value <= reference;
	case D3DCMP_GREATER: return value > reference;
	case D3DCMP_NOTEQUAL: return value != reference;
	case D3DCMP_GREATEREQUAL: return value >= reference;
	default: return 1;                          /* always (0x207) */
	}
}

/* A stage that reads only the first level and uses the same filter
   near and far. An anisotropic stage may still need the coordinate
   changes to choose its samples. No path counts these reads among
   the reads under the minifying filter. */
static inline int port_level_free(struct port_sampler const *s)
{
	return !s->mip_reads && (s->min_filter == D3DTEXF_LINEAR) == (s->mag_filter == D3DTEXF_LINEAR);
}

DWORD port_swizzle3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth);
void port_texel_bytes(struct port_sampler const *s, BYTE const *p, float out[4]);
void port_texel(struct port_sampler const *s, DWORD x, DWORD y,
	float out[4]);
void port_sampler_level_of(struct port_sampler const *sampler, DWORD level, struct port_sampler *out);
int port_decode_mode(void);
int port_pixel_spread_together(void);
unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[8], DWORD most,
	float *lod, float step[2]);
void port_sampler_face_level(struct port_sampler const *s, DWORD level, size_t face_offset,
	struct port_sampler *out);
void port_sample(struct port_sampler const *s, float u, float v, int linear, float out[4]);
void port_sample3(struct port_sampler const *s, float u, float v, float w, int linear, float out[4]);
void port_sample_lod(struct port_pixel_state const *state, struct port_sampler const *s, size_t face_offset,
	float u, float v, float lod, float out[4]);
void port_sample_shadow(struct port_pixel_state const *state, struct port_sampler const *s,
	float const coordinates[4], float lod, float out[4]);
void port_sample_volume(struct port_pixel_state const *state, struct port_sampler const *s, float u, float v,
	float w, float lod, float out[4]);
void port_sample_cube(struct port_pixel_state const *state, DWORD stage, float const direction[3], float lod,
	float out[4]);
void port_sample_flat(struct port_pixel_state const *state, struct port_sampler const *s, DWORD stage, float u,
	float v, float out[4]);
void port_sampler_setup(DWORD stage, struct port_sampler *s, int kind);
/* a state gathered ahead of its draw may never be drawn: while this is set, a note of
   its textures is not written */
extern int port_pixel_ahead;
void port_pixel_note(char const *message);

/* ---- a pixel, one at a time (graphics_pixel.c, graphics_pixel_colors.c) ---- */

void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4]);
/* Run a pixel's texture stages at the coordinates TEXTURE and put each result in its register (T0 to T3).
   PORT_MODE_COORDINATES writes the coordinates themselves, clamped to [0, 1]. A stage that produces no register
   result leaves its register unchanged. */
void port_pixel_textures(struct port_pixel_state const *state, float const texture[4][4], float registers[16][4]);
void port_dot_vector(float const texel[4], DWORD mapping, float out[3]);
void port_pixel_push_numbers(DWORD stage, float numbers[4]);

extern float const port_spread_at[PORT_SPREAD_READS][8], port_spread_over[8];
extern float const port_scale_bias[8], port_scale_factor[8];

/* the registers a program reads and writes, four parts each (red, green,
   blue, alpha); the numbers are the input bytes' low four bits */
enum
{
	PORT_REG_ZERO = 0, PORT_REG_C0 = 1, PORT_REG_C1 = 2, PORT_REG_FOG = 3, PORT_REG_V0 = 4, PORT_REG_V1 = 5,
	PORT_REG_T0 = 8, PORT_REG_R0 = 12, PORT_REG_R1 = 13, PORT_REG_V1R0 = 14, PORT_REG_EF = 15
};

/* ---- a cube map's faces, and the level of detail of the reads whose
   place is worked out at the pixel: graphics_lod.h's steps as
   single-precision C arithmetic, each kept as written (no multiply joined
   with an add: the shader's NoContraction decoration is the same rule) ---- */

#pragma STDC FP_CONTRACT OFF
#define LOD_T float
#define LOD_B int
#define LOD_PARAM
#define LOD_ARG
#define LOD_FN(name) port_lodc_##name
#define LOD_CONST(x) (x)
#define LOD_ADD(a, b) ((a) + (b))
#define LOD_SUB(a, b) ((a) - (b))
#define LOD_MUL(a, b) ((a) * (b))
#define LOD_OVER(a) (1.0f / (a))
#define LOD_NEG(a) (-(a))
#define LOD_ABS(a) fabsf(a)
#define LOD_GT(a, b) ((a) > (b))
#define LOD_GE(a, b) ((a) >= (b))
#define LOD_AND(a, b) ((a) && (b))
#define LOD_SEL(condition, a, b) ((condition) ? (a) : (b))
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"   /* (some files call only a few of them) */
#include "graphics_lod.h"
#pragma clang diagnostic pop
#pragma STDC FP_CONTRACT DEFAULT

/* ---- a draw's plan (graphics_plan.c) ---- */

#define PORT_PLAN_BANDS PORT_RASTER_BANDS
#define PORT_PLAN_C0(stage) (16 + 2 * (stage))
#define PORT_PLAN_C1(stage) (17 + 2 * (stage))
#define PORT_PLAN_FINAL_C0 32
#define PORT_PLAN_FINAL_C1 33
#define PORT_PLAN_SLOTS 34

/* A stage can write either product, their sum or the selected product.
   It can also copy the blue component of AB or CD into alpha.
   This works for ordinary products and dot products alike. */
enum { PORT_PLAN_AB, PORT_PLAN_CD, PORT_PLAN_SUM, PORT_PLAN_AB_BLUE, PORT_PLAN_CD_BLUE };

/* an input: the slot whose color (or alpha in each part) the color lanes
   read, and the slot and lane (the alpha, 3, or the blue, 2) the alpha
   lane reads */
struct port_plan_input
{
	unsigned char color_slot, color_alpha, alpha_slot, alpha_lane;
	/* the same read in fewer steps (each the same bits): 1 when the color
	   lanes and the alpha lane read one register's color and alpha (the
	   register as it is), 2 when they read one register's alpha (it in
	   every lane), else 0; and whether every lane, or none, is clamped,
	   and whether no lane's sign is flipped */
	unsigned char whole, clamp_all, clamp_none, negate_none;
};

struct port_plan_write
{
	port_ivec lanes;
	unsigned slot, source;
};

/* an input's part as a span reads it (port_plan_read's steps for one
   lane): the slot and part it reads, whether it is clamped and its sign
   flipped (its factor and addend: the stage's span_factor and span_bias) */
struct port_span_part
{
	unsigned char slot, part, clamp, negate;
};

struct port_plan_stage
{
	/* the four inputs' mappings lane by lane: clamped or not, the sign
	   flipped or not, then a factor and an addend */
	port_ivec clamp[4], negate[4];
	port_vec factor[4], bias[4];
	/* the outputs' scale (port_scale_bias, port_scale_factor) lane by
	   lane, and the lanes whose sum is the multiplexer's choice */
	port_vec scale_bias, scale_factor;
	port_ivec mux;
	struct port_plan_write write[8];
	struct port_plan_input input[4];
	int need_ab, need_cd, need_sum, ab_dot, cd_dot, muxes, writes;
	/* keep_ab is set if a write takes AB or copies its blue to alpha.
	   keep_cd means the same for CD. Only products used by these
	   writes need their own scaling. */
	int keep_ab, keep_cd;
	/* the inputs that read constants alone (the zero register, the stage's
	   constants) as they come out of their mappings, and the products of
	   two such: worked out once a draw, by the same steps on the same
	   values, with the same floating-point environment as the drawing
	   threads */
	port_vec known_value[4], ab_value, cd_value;
	int known[4], ab_known, cd_known;
	/* each input's four parts as a span reads them; the numbers a span
	   takes, each in every lane (an input's factor and addend, the
	   outputs' scale, the known inputs and products) */
	struct port_span_part span[4][4];
	port_vec span_factor[4][4], span_bias[4][4], span_scale_bias[4], span_scale_factor[4];
	port_vec span_known[4][4], span_ab[4], span_cd[4];
};

/* Each input byte selects a register, the channel and a mapping.
   The final combiner uses only the mapping's inversion bit. */
enum
{
	PORT_INPUT_REGISTER = 0x0f, PORT_INPUT_ALPHA_SHIFT = 4, PORT_INPUT_MAPPING_SHIFT = 5,
	PORT_INPUT_INVERT = 1 << PORT_INPUT_MAPPING_SHIFT,
	PORT_FINAL_INPUT_MASK = PORT_INPUT_REGISTER | PORT_INPUT_ALPHA | PORT_INPUT_INVERT
};

/* a final combiner input: a slot's color (or alpha in each part), zero,
   V1 + R0 or E times F; inverted or not */
enum { PORT_PLAN_FINAL_SLOT, PORT_PLAN_FINAL_ZERO, PORT_PLAN_FINAL_SUM, PORT_PLAN_FINAL_EF };
/* The final combiner's inputs in the plan's order: E and F come first, since A to D can read their product. */
enum
{
	PORT_FINAL_E, PORT_FINAL_F, PORT_FINAL_A, PORT_FINAL_B, PORT_FINAL_C, PORT_FINAL_D, PORT_FINAL_INPUTS
};

struct port_plan_final_input
{
	unsigned char kind, slot, alpha, invert;
};

/* how a level's texel is read: port_texel itself, rows at the pitch, the
   swizzled order with the masks below, compressed blocks */
enum { PORT_PLAN_READ_TEXEL, PORT_PLAN_READ_ROWS, PORT_PLAN_READ_SWIZZLED, PORT_PLAN_READ_BLOCKS };

struct port_plan_band;
struct port_plan_level;
struct port_kept_level;

/* four or eight pixels' reads of their levels as 32-bit words
   (graphics_wide.c): each lane's four texels together, a volume's second
   four PORT_WIDE_MOST_LANES further on; with HOW's low bit set or a
   volume's POINT set, the first alone */
#define PORT_WIDE_MOST_LANES 8
struct port_wide_places;
struct port_wide_tile;
struct port_plan_texture;
typedef void (*port_wide_fetch)(struct port_plan_level const *const levels[], struct port_wide_places const *at,
	int how, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes);
typedef void (*port_wide_fetch_volume)(struct port_plan_texture const *texture,
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes);

struct port_plan_level
{
	struct port_sampler s;           /* port_sampler_level_of's copy (its level table is not filled) */
	float width, height;             /* the level's size as floats */
	int read;
	DWORD swizzle_mask, swizzle_common;
	/* A power-of-two dimension wraps by masking with size - 1.
	   All bits are set when the mask must leave the coordinate alone. */
	DWORD wrap_u, wrap_v;
	/* PORT_W(turn) loads four words per level and groups like values
	   from different levels into vectors. A scale is 1 for coordinates
	   already in texels, otherwise the size of that dimension. */
	float __attribute__((aligned(16))) scale_and_wrap[4];  /* u and v scales, then the bits of wrap_u and wrap_v */
	int limits_and_wrap_w[4];   /* last column, row and slice, then the wrap mask for w */
	float depth_scale[4];       /* depth in the first word */
	unsigned short volume_at[3];  /* start of this level in each of the three volume tables */
	/* which of a stage's two tiles the level's compressed blocks are kept in
	   (port_wide_tiles): 1 for an odd level, 0 for an even one, so the two
	   levels a pixel weighs do not put out each other's blocks */
	unsigned tile;
	/* the level's texels kept worked out (port_kept_of): NULL, the choice
	   is still open; port_kept_none, the draw reads the memory */
	struct port_kept_level const *kept;
};

/* the kinds of a stage's levels (of a cube map every face's) that eight pixels read together */
enum port_flat_read
{
	PORT_FLAT_NONE,
	PORT_FLAT_BLOCKS,     /* compressed blocks */
	PORT_FLAT_SWIZZLED,   /* 32-bit texels, a palette's indices or grays, in the swizzled order */
	PORT_FLAT_ROWS,       /* 32-bit texels in rows (rows_words) */
	PORT_FLAT_PAIRS       /* pairs in the swizzled order */
};

#define PORT_WIDE_VOLUME 512   /* a volume side's texels over its levels, at most */

/* Formats of rows that the lanes can read as adjacent 32-bit words. */
enum { PORT_ROWS_NONE, PORT_ROWS_ALPHA, PORT_ROWS_OPAQUE };

struct port_plan_texture
{
	/* 1 when the levels below are there for the stage's flat reads
	   (PORT_MODE_FLAT, PORT_MODE_BUMP or PORT_MODE_DOT_FLAT on a texture
	   that is no cube map and no depth texture) */
	int fast;
	float numbers[8];                /* port_stage_lod_numbers' */
	struct port_plan_level level[PORT_SAMPLER_LEVELS];
	/* 1 when each face's levels are there for a cube map's reads
	   (PORT_MODE_CUBE, PORT_MODE_DOT_CUBE and PORT_MODE_REFLECTION;
	   port_sampler_face_level's: the face's bytes, the edges clamped) */
	int cube_fast;
	struct port_plan_level faces[6][PORT_SAMPLER_LEVELS];
	/* the stage's reads as words (neither: it is off, reads a depth map
	   or goes pixel by pixel), whether the format gives alpha 1
	   with borders off, and how many parts from red on match red (0 if unknown) */
	port_wide_fetch fetch;
	port_wide_fetch_volume fetch_volume;
	int alpha_one, gray;
	/* a light's depth map whose compared texels the lanes read side by side
	   (PORT_W(shadow)): 1, and the masks its whole texels are and'ed with
	   (as a level's wrap_u and wrap_v) */
	int shadow;
	int shadow_wrap[2];
	/* the parts the eight-pixel combiners read or FED asks for (a bit
	   each), and those with the parts that are copies or 1; every one
	   where the combiners run another way */
	int parts, held;
	/* those of PARTS that are no copy of another and not 1 */
	int own;
	/* the parts whose bytes are signed numbers, as a pair's may be (a bit each) */
	int signs;
	/* One bit per texel component needed for a later stage's dot product,
	   the water's shifted texture lookup or the alpha kill test.
	   These components are needed even if the combiners ignore them. */
	int fed;
	/* Edge handling beyond clamp and wrap on a power of two (graphics_wide.c).
	   PORT_EDGE_BORDER_U, _V and _W mark the border along u, v or a volume's w.
	   If any axis mirrors or wraps on another size, that level sets only
	   PORT_EDGE_PER_LANE. port_wide_edges then handles all its axes. */
	int edges;
	/* the read ignores level of detail (only level 0 read, matching
	   filters and no spread) or the stage only takes a dot product */
	int any_level;
	/* a bound on the squared change per pixel (rho) at or below which
	   the stage is surely not minified (0 disables the test) */
	float near_most;
	/* the reads a pixel takes at most along its longer side
	   (port_pixel_spreads' stages; else 1) */
	unsigned most;
	/* One more than an earlier flat stage with the same NUMBERS and MOST
	   (0 if none qualifies). Both stages must have ANY_LEVEL clear.
	   Where their coordinates' planes are the same too, so are their
	   levels. */
	int like;
	/* 1 when the plan has flat or cube map levels but no fetch function
	   for their words. Each lane then reads its own texel (port_sample).
	   Volumes have a separate fetch function. */
	int apart;
	/* PORT_ROWS_ALPHA or PORT_ROWS_OPAQUE for port_wide8_beside, else PORT_ROWS_NONE. */
	int rows_words;
	/* which reads port_wide8_flat takes, where no texel is the border */
	enum port_flat_read flat;
	/* An eight-pixel span with a flat reader may try several reads
	   together (port_wide8_flat_spread). If that fails, it takes
	   them separately. */
	int together;
	/* a swizzled volume's places: the columns, rows and slices of one level
	   after another (a level's volume_at has its start in each), spread to
	   their own bits of a texel's place */
	uint32_t volume[3][PORT_WIDE_VOLUME];
};

/* whether a stage's texels come from its levels, by a reader or a lane at a
   time (else from a shadow map, or the stage is off) */
static inline int port_wide_reads(struct port_plan_texture const *t)
{
	return t->fetch || t->fetch_volume || t->apart;
}

/* Index of the stage's read count in the span's levels (PORT_PIXEL_LEVELS).
   The next two entries hold the steps in u and v. */
#define PORT_PIXEL_SPREAD(stage) (PORT_TEXTURE_STAGES + 3 * (stage))

#define PORT_SPAN 4                  /* the pixels a span shades together */
#define PORT_SPAN_INPUTS 7           /* V0, V1, the fog register, T0 to T3 */

/* a drawing thread's own (on cache lines of its own): the registers
   (with the draw's constants in their slots) and, under the check, the
   plain way's copy of the state and what the check found */
struct __attribute__((aligned(64))) port_plan_band
{
	port_vec r[PORT_PLAN_SLOTS];
	struct port_pixel_state shadow;
	struct port_pixel_counts shadow_counts;
	unsigned long compared, color_different, lod_different, finish_different, bytes_compared, bytes_different;
	/* the span's registers, each part of each a vector of the span's
	   pixels (s[slot][part][pixel]), with the draw's constants in their
	   slots */
	port_vec s[PORT_PLAN_SLOTS][4];
	/* the machine code's working values, right after the span's registers
	   (the code reaches both from one address): AB, CD and the sum's four
	   parts, then the final combiner's four parts; and, under the code's
	   check, the registers as the span found them and what the check
	   found */
	port_vec span_work[16];
	port_vec span_saved[PORT_PLAN_SLOTS][4];
	unsigned long code_compared, code_different;
	/* each pixel's inputs as port_pixel_plan_span_pixel left them (V0, V1,
	   the fog register, T0 to T3: four parts each) */
	port_vec span_in[PORT_SPAN_INPUTS][PORT_SPAN];
	/* under the check, each pixel's color from the plain way */
	float span_reference[PORT_SPAN][4];
	/* the triangle's planes as port_pixel_plan_lods_at reads them, set out
	   by port_pixel_plan_lods_triangle once per triangle in this band
	   in the plain rasterizer or once per group with planes in port_wide_alone.
	   A stage takes one lane (its
	   planes of u and v over w, 0 for a stage with no planes, and its texel
	   scale), and for each stage whose coordinates a cube map,
	   dot product or spread needs, each plane number of its four coordinates
	   side by side (a coordinate a lane) */
	port_vec lod_p0[2], lod_p1[2], lod_p2[2], lod_n0, lod_n1;
	port_vec need_p[PORT_TEXTURE_STAGES][3];
};

/* a band's span of pixels waiting for their levels of detail
   (port_pixel_plan_span_wait keeps each pixel's inputs; then
   port_pixel_plan_span_lods works out the span's levels at once, a pixel
   a lane): each pixel's inputs, and its coordinates for the reads that
   need them (as port_pixel_plan_lods_at sets the point). Kept beside the
   bands, not in them, so it moves nothing in the band's layout. */
struct __attribute__((aligned(64))) port_plan_wait
{
	port_vec point[PORT_SPAN][PORT_TEXTURE_STAGES][3];
	float diffuse[PORT_SPAN][4], specular[PORT_SPAN][4], texture[PORT_SPAN][4][4];
	float fog[PORT_SPAN];
	unsigned long spans, redone;      /* the spans worked out at once; those redone pixel by pixel */
};

/* a band's registers for eight pixels (port_plan_band's s at twice the
   width, the sixteen a program names), and the values its code keeps
   beside them */
#define PORT_WIDE_KEPT 48
struct __attribute__((aligned(64))) port_wide_register
{
	float s[16][4][PORT_WIDE_MOST_LANES];
	float kept[PORT_WIDE_KEPT][PORT_WIDE_MOST_LANES];
};
#define PORT_WIDE_REGISTERS 64   /* the vectors of S */

/* port_plan_wide_of chooses how a draw runs its texture stages.
   NONE runs them one pixel at a time. The color combiners can still
   run on four pixels together. PLAIN runs the stages side by side.
   FED also runs them side by side and lets a stage use an earlier
   stage's texel for water or a dot product. */
enum { PORT_WIDE_NONE, PORT_WIDE_PLAIN, PORT_WIDE_FED };

struct port_pixel_plan
{
	/* CHECK: the plain way runs too and is compared. NEAREST: lrintf and a
	   float sum both round to the nearest (port_pixel_rounds_nearest).
	   PROGRAM: the draw has a pixel program. FOG: the fog register's alpha is
	   the pixel's fog factor. MUX_MSB: the multiplexer goes by the high bit of
	   R0's alpha byte, else by the low one. COUNT: the program's combiner
	   stages, 8 at most */
	int check, nearest, program, fog, mux_msb;
	DWORD count;
	/* the stages that read a cube map at their own coordinates
	   (PORT_MODE_CUBE, the sampler on). The wide reader uses level 0
	   where it can skip the per-pixel level calculation. */
	DWORD cube_lods;
	/* the texture stages whose mode reads or sets anything, in order */
	DWORD used[PORT_TEXTURE_STAGES], used_count;
	port_vec fog_color, blend_color;
	struct port_plan_stage stages[8];
	struct port_plan_final_input final[PORT_FINAL_INPUTS];
	unsigned g_slot, g_lane, g_invert;
	int v1_invert, r0_invert, sum_clamp;
	/* the final combiner's inputs that read constants alone, worked out
	   once a draw (as port_plan_known_of's), A times B plus (1 - A) times C
	   when all three are such, and whether A through D read V1 + R0 or
	   E times F */
	port_vec final_value[PORT_FINAL_INPUTS], abc_value;
	int final_known[PORT_FINAL_INPUTS], abc_known, needs_sum, needs_ef;
	struct port_plan_texture textures[PORT_TEXTURE_STAGES];
	/* the draw's constants in their slots (the slots from PORT_PLAN_C0(0)
	   on), which each band copies into its own */
	port_vec constants[PORT_PLAN_SLOTS];
	int busy;                /* a draw holds the plan, until port_pixel_plan_end */
	unsigned long draws;     /* this draw's number among those given a plan, over every plan, from 1 */
	/* the draw's pixels go through the combiners a span at a time (a pixel
	   program, and HALO2_PORT_PIXEL_SPAN not 0); the registers below 16 a
	   span sets to 0 first (a bit each: those the program reads, but not
	   V0, V1, the fog register and T0 to T3, which the span's inputs set
	   whole; R0 always, whose alpha alone they set) */
	int spans;
	unsigned span_zero;
	port_vec span_final[PORT_FINAL_INPUTS][4], span_abc[4];
	/* how the draw's spans go (PORT_WIDE_PLAIN and so on), the inputs they read
	   (PORT_WIDE_READS_...), the texture registers no stage sets, which
	   start at 0; and the draw's program for eight pixels, from the span's
	   registers to its colors: as machine code, or as a list of steps where
	   none is written (port_mix_of; both NULL: the span goes through the
	   combiners for four) */
	int wide;
	unsigned wide_reads, wide_zero;
	void (*code_eight)(void *s, void *output_colors);
	struct port_mix_do const *steps;
	/* The stages that discard a pixel when the texel's alpha is at least
	   -PORT_ALPHA_KILLED and less than PORT_ALPHA_KILLED. See port_plan_kill_of. */
	unsigned kill;
	/* the stages (a bit each) whose texture is one color, and its parts
	   (port_plan_alike_of) */
	unsigned alike;
	float alike_value[PORT_TEXTURE_STAGES][4];
	/* the draw leaves a pixel's color as it was when selected parts of
	   a texel, an interpolated color or a pair of texels are zero
	   (port_pixel_plan_dark): 1, the parts of each stage's
	   texel and then of V0 and V1 that must all be 0 (a bit each; 0: it
	   does not say), the pairs of stages, the stages in the order they
	   are read, and how many of them are always read */
	int dark;
	unsigned char dark_parts[PORT_TEXTURE_STAGES + 2], dark_twos[PORT_TEXTURE_STAGES];
	DWORD dark_order[PORT_TEXTURE_STAGES], dark_read;
	/* whether a dot-product read's texels depend on its level of detail,
	   which comes from the stages' coordinates and their changes at the
	   pixel */
	int points;
	/* the draw's four-pixel combiners as machine code (NULL makes
	   the four-pixel path use port_span_combine), and whether each span
	   runs both and compares them (HALO2_PORT_PIXEL_CODE=check) */
	void (*code)(port_vec (*s)[4]);
	int code_check;
};

/* the plans of the draws in flight, and one more for a draw drawn at once. Draw N
   takes plan N modulo the draws in flight, the plan of a draw done before it is
   begun; its machine code has a region of its own, so that stays while it is
   drawn. On 32-bit x86 a plan is about 350 KB. A plan no draw takes
   is never touched */
#define PORT_PLAN_POOL 128
extern struct port_pixel_plan port_plan_pool[PORT_PLAN_POOL];
/* over every plan, for the checks' lines: draws given machine code
   (eight-pixel code counts only outside the wide check) and
   failed attempts to generate four-pixel machine code */
extern unsigned long port_code_draws_all, port_code_refused_all;
void port_plan_last_report(void);   /* the last counts of the plan's and the code's checks */
extern int port_plan_last_told;

/* ---- what the plan's files share: graphics_plan.c, the graphics_plan_*.c and
   graphics_wide.c ---- */

extern struct port_plan_band port_plan_bands[PORT_PLAN_BANDS];
extern struct port_plan_wait port_plan_waits[PORT_PLAN_BANDS];

/* Round X, a value from 0 to 255 or NaN, to a whole number as port_whole_of
   does. The plan's NEAREST allows a faster way: when lrintf and a float sum
   both round to the nearest, the value added to 2^23 and taken off again is
   the nearest whole number, ties to even */
static inline __attribute__((always_inline)) long port_plan_whole_of(struct port_pixel_plan const *plan, float x)
{
	return plan->nearest && x == x ? (long)((x + 8388608.0f) - 8388608.0f) : port_whole_of(x);
}

/* four pixels' four parts (a vector a pixel) as four parts' pixels (a
   vector a part), and back: moves only */
static inline __attribute__((always_inline)) void port_span_turn(port_vec const in[4], port_vec out[4])
{
	port_vec t0 = __builtin_shufflevector(in[0], in[1], 0, 4, 1, 5);
	port_vec t1 = __builtin_shufflevector(in[2], in[3], 0, 4, 1, 5);
	port_vec t2 = __builtin_shufflevector(in[0], in[1], 2, 6, 3, 7);
	port_vec t3 = __builtin_shufflevector(in[2], in[3], 2, 6, 3, 7);
	out[0] = __builtin_shufflevector(t0, t1, 0, 1, 4, 5);
	out[1] = __builtin_shufflevector(t0, t1, 2, 3, 6, 7);
	out[2] = __builtin_shufflevector(t2, t3, 0, 1, 4, 5);
	out[3] = __builtin_shufflevector(t2, t3, 2, 3, 6, 7);
}

/* graphics_plan.c */
void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level);
void port_plan_report_difference(char const *what, struct port_pixel_state const *state, float const plan_value[4],
	float const reference[4]);

/* Unpack a color word into red, green, blue and alpha for the plan. */
static inline __attribute__((always_inline)) port_vec port_plan_color(DWORD word)
{
	float parts[4];
	port_word_color(word, parts);
	return port_vload(parts);
}

/* Shade the reference pixel at the same levels and coordinates for either check. */
static inline __attribute__((always_inline)) void port_plan_shade_reference(struct port_plan_band *b,
	struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float reference[4])
{
	memcpy(b->shadow.lods, state->lods, sizeof(b->shadow.lods));
	memcpy(b->shadow.point, state->point, sizeof(b->shadow.point));
	b->shadow.point_set = state->point_set;
	port_pixel_shade(&b->shadow, diffuse, specular, texture, fog, reference);
}

/* graphics_plan_color.c */
void port_plan_program_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
unsigned port_plan_registers_of(struct port_pixel_plan const *plan);
void port_plan_combine(struct port_pixel_plan const *plan, port_vec *r, float out[4]);
void port_span_combine(struct port_pixel_plan const *plan, port_vec (*s)[4], port_vec out[4]);

/* graphics_wide.c */
void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
int port_pixel_alike(void);   /* whether HALO2_PORT_PIXEL_ALIKE leaves it on */
void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state);

/* ---- a level's words (graphics_wide.c and graphics_kept.c read them) ---- */

/* a block's four colors and eight alphas as words */
struct __attribute__((aligned(32))) port_wide_parts
{
	uint32_t alphas[8], colors[4];
};

/* Expand the two RGB565 endpoints into the four colors of a compressed block.
   DXT1 uses the midpoint and transparent black when the first endpoint
   is no greater than the second. Otherwise interpolate in thirds.

   As in port_block_texel, repeat the high bits to expand each component
   to eight bits. Move blue, green and red to the top of 16-bit lanes and
   keep the high half of each product (0x108 for five bits, 0x104 for six).
   The high half of a sum times 21846 gives the sum divided by three
   for every sum up to 765. */
static inline __attribute__((always_inline)) void port_wide_colors_of(struct port_wide_parts *p, uint32_t ends, int kind)
{
	__m128i two = _mm_cvtsi32_si128((int)ends), end, turned, between, words;
	two = _mm_unpacklo_epi16(two, two);
	two = _mm_shuffle_epi32(two, _MM_SHUFFLE(1, 1, 0, 0));
	end = _mm_mullo_epi16(_mm_and_si128(two, _mm_setr_epi16(0x1f, 0x7e0, (short)0xf800, 0, 0x1f, 0x7e0, (short)0xf800, 0)),
		_mm_setr_epi16(2048, 32, 1, 0, 2048, 32, 1, 0));
	end = _mm_mulhi_epu16(end, _mm_setr_epi16(0x108, 0x104, 0x108, 0, 0x108, 0x104, 0x108, 0));
	turned = _mm_shuffle_epi32(end, _MM_SHUFFLE(1, 0, 3, 2));
	if (kind != PORT_TEXEL_DXT1 || (ends & 0xffff) > (ends >> 16))
	{
		between = _mm_mulhi_epu16(_mm_add_epi16(_mm_add_epi16(end, end), turned), _mm_set1_epi16(21846));
		words = _mm_packus_epi16(end, between);
		if (kind == PORT_TEXEL_DXT1)
			words = _mm_or_si128(words, _mm_set1_epi32((int)0xff000000u));
	}
	else
	{
		between = _mm_move_epi64(_mm_srli_epi16(_mm_add_epi16(end, turned), 1));
		words = _mm_or_si128(_mm_packus_epi16(end, between), _mm_setr_epi32((int)0xff000000u, (int)0xff000000u,
			(int)0xff000000u, 0));
	}
	_mm_store_si128((__m128i *)p->colors, words);
}

/* port_block_texel's alphas, each in its word's top byte: the two ends
   weighed in sevenths or fifths (the high half of a sum times 9363 is the
   sum over 7 for every sum up to 1785, times 13108 over 5 up to 1275) */
static inline __attribute__((always_inline)) void port_wide_alphas_of(struct port_wide_parts *p, uint32_t ends)
{
	unsigned a0 = ends & 255, a1 = ends >> 8;
	__m128i first = _mm_set1_epi16((short)a0), second = _mm_set1_epi16((short)a1), v;
	if (a0 > a1)
		v = _mm_mulhi_epu16(_mm_add_epi16(_mm_mullo_epi16(first, _mm_setr_epi16(7, 0, 6, 5, 4, 3, 2, 1)),
			_mm_mullo_epi16(second, _mm_setr_epi16(0, 7, 1, 2, 3, 4, 5, 6))), _mm_set1_epi16(9363));
	else
		v = _mm_or_si128(_mm_mulhi_epu16(_mm_add_epi16(_mm_mullo_epi16(first, _mm_setr_epi16(5, 0, 4, 3, 2, 1, 0, 0)),
			_mm_mullo_epi16(second, _mm_setr_epi16(0, 5, 1, 2, 3, 4, 0, 0))), _mm_set1_epi16(13108)),
			_mm_setr_epi16(0, 0, 0, 0, 0, 0, 0, 255));
	v = _mm_slli_epi16(v, 8);
	_mm_store_si128((__m128i *)p->alphas, _mm_unpacklo_epi16(_mm_setzero_si128(), v));
	_mm_store_si128((__m128i *)(p->alphas + 4), _mm_unpackhi_epi16(_mm_setzero_si128(), v));
}

static inline __attribute__((always_inline)) DWORD port_wide_bytes(int kind)
{
	return kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888 ? 4 : kind == PORT_TEXEL_ARGB4444 ||
		kind == PORT_TEXEL_A8Y8 || kind == PORT_TEXEL_PAIR ? 2 : 1;
}

/* The low byte of each decoded word is blue for the software path and red for the card. */
enum { PORT_BLUE_FIRST, PORT_RED_FIRST };

/* Return the size of a compressed 4 by 4 block. DXT3 and DXT5 add eight bytes of alpha. */
static inline __attribute__((always_inline)) DWORD port_wide_block_bytes(int kind)
{
	return kind == PORT_TEXEL_DXT1 ? 8 : 16;
}

/* Return a swizzled texel's offset in texels. Column and row bits interleave.
   For a volume, use the first slice. */
static inline __attribute__((always_inline)) DWORD port_swizzled_texel_offset(
	struct port_sampler const *s, DWORD x, DWORD y)
{
	return s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height, s->depth) : port_swizzle(x, y, s->width, s->height);
}

/* four color words in the order the graphics card's image takes them */
static inline __attribute__((always_inline)) __m128i port_bytes_red_first(__m128i v)
{
	__m128i const low = _mm_set1_epi32(0xff);
	return _mm_or_si128(_mm_and_si128(v, _mm_set1_epi32((int)0xff00ff00u)),
		_mm_or_si128(_mm_and_si128(_mm_srli_epi32(v, 16), low), _mm_slli_epi32(_mm_and_si128(v, low), 16)));
}

/* Decode the sixteen texels of the compressed block at BLOCK.
   Two bits select each color, starting with the low bits.
   DXT3 and DXT5 start with zero in each color's alpha byte.
   DXT3 multiplies each four-bit alpha by 17 to fill that byte.
   DXT5 uses three bits to select one of eight alpha values. */
static inline __attribute__((always_inline)) void port_wide_block_texels(uint32_t texels[16], BYTE const *block,
	int kind, int red_first)
{
	struct port_wide_parts parts;
	uint32_t ends, bits, bytes[4];
	unsigned k;
	memcpy(bytes, block, port_wide_block_bytes(kind));
	ends = bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2];
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	port_wide_colors_of(&parts, ends, kind);
	/* (the four colors turned once, before the sixteen choices) */
	if (red_first)
		_mm_store_si128((__m128i *)parts.colors, port_bytes_red_first(_mm_load_si128((__m128i const *)parts.colors)));
	for (k = 0; k < 16; k++, bits >>= 2)
		texels[k] = parts.colors[bits & 3];
	if (kind == PORT_TEXEL_DXT3)
		for (k = 0; k < 16; k++)
			texels[k] |= ((bytes[k >> 3] >> (4 * (k & 7))) & 15) * (17u << 24);
	else if (kind == PORT_TEXEL_DXT5)
	{
		port_wide_alphas_of(&parts, bytes[0] & 0xffff);
		bits = (bytes[0] >> 16) | (bytes[1] << 16);
		for (k = 0; k < 8; k++, bits >>= 3)
			texels[k] |= parts.alphas[bits & 7];
		bits = bytes[1] >> 8;
		for (k = 8; k < 16; k++, bits >>= 3)
			texels[k] |= parts.alphas[bits & 7];
	}
}

/* a texel's bytes as a word; the default uses p[0] as a palette index if a palette is set */
static inline __attribute__((always_inline)) uint32_t port_wide_word(struct port_sampler const *s, int kind,
	BYTE const *p)
{
	uint32_t v;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888:
		memcpy(&v, p, sizeof(v));
		return v;
	case PORT_TEXEL_XRGB8888:
		memcpy(&v, p, sizeof(v));
		return v | 0xff000000u;
	case PORT_TEXEL_ARGB4444:
		v = port_word16(p);
		return ((v & 0xf) | ((v & 0xf0) << 4) | ((v & 0xf00) << 8) | ((v & 0xf000) << 12)) * 17;
	case PORT_TEXEL_Y8: return p[0] * 0x010101u | 0xff000000u;
	case PORT_TEXEL_AY8: return p[0] * 0x01010101u;
	case PORT_TEXEL_A8: return ((uint32_t)p[0] << 24) | 0xffffffu;
	case PORT_TEXEL_A8Y8: return p[0] * 0x010101u | ((uint32_t)p[1] << 24);
	case PORT_TEXEL_PAIR: return port_word16(p) * 0x10001u;
	default: return s->palette ? s->palette[p[0]] : 0;   /* PORT_TEXEL_P8 */
	}
}

/* the colors among the four parts of a texel or a register, red the lowest bit; alpha is 8 */
enum { PORT_PARTS_RGB = 7 };

/* a texel's kind for the readers of words: a pair's bytes lie the same whichever of its parts are signed
   (port_plan_texture's SIGNS) */
static inline int port_wide_kind(int kind)
{
	return kind >= PORT_TEXEL_PAIR && kind < PORT_TEXEL_DXT1 ? PORT_TEXEL_PAIR : kind;
}

/* a stage's OWN, from its PARTS */
int port_wide_own(struct port_plan_texture const *t);

/* ---- a draw's color program (graphics_combiners.c, graphics_combiners_eight.c) ---- */

/* A step's work on the vectors A, B and C and the step's number.
   ADD, SUB, MUL and MUL_ADD (A times B, plus C) are sums and products.
   ADD_NUMBER and MUL_NUMBER take the number in place of B. NUMBER_SUB is the
   number less A. MUL_ADD_NUMBER is A times the number, plus SECOND.
   LEAST is the smaller of A and the number, MOST the larger. BOUNDS is LEAST
   with the number, then MOST with SECOND. BIT is all ones in a lane where A,
   as a whole number, has none of the number's bits set. PICK is B in the
   lanes where A is all ones, else C. NUMBER puts the number in a place. OUT
   gives A out as a part of the color. END stops the program.

   A sum, a product or a bound with a number has the number in the step. A
   number that is chosen or given out is put in a place first. Two steps can
   be one where the second alone reads what the first makes: a product and
   what is added to it, the two bounds of a value */
#define PORT_DO_WORKS(work) \
	work(ADD) work(ADD_NUMBER) work(SUB) work(NUMBER_SUB) work(MUL) work(MUL_NUMBER) work(MUL_ADD) work(MUL_ADD_NUMBER) \
	work(LEAST) work(MOST) work(BOUNDS) work(BIT) work(PICK) work(NUMBER) work(OUT) work(END)
#define PORT_DO_NAME(name) PORT_DO_##name,
enum { PORT_DO_WORKS(PORT_DO_NAME) PORT_DO_COUNT };

/* A, B, C and INTO index vectors in struct port_wide_register, starting with
   the span's registers and continuing with the kept values. For PORT_DO_OUT,
   INTO selects the color component. SECOND: the lower of two bounds, or what
   is added to a product with a NUMBER */
struct port_mix_do
{
	unsigned short work, into, a, b, c;
	float number, second;
};

void port_plan_code_of(struct port_pixel_plan *plan);
int port_plan_eight_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
int port_pixel_code_mode(void);

/* ---- levels kept worked out (graphics_kept.c) ---- */

extern unsigned long port_kept_beats;   /* The clock of the levels' use. The device thread adds one for each
                                           software draw, queued clear or queued copy back to a swizzled target.
                                           It adds PORT_KEPT_MOVE when port_kept_epoch advances. */

/* a level kept worked out */
struct port_kept_level
{
	uint32_t *texels;                    /* the first row's first texel; NULL: not worked out */
	unsigned row;                        /* stride in texels, round width up to 4, add 1, round up to 16 */
	/* what it is of */
	BYTE const *bits;
	DWORD const *palette;
	DWORD width, height, pitch;
	int kind, read;
	size_t bytes;                        /* the level's own */
	unsigned long hash;
	/* what it was worked out from */
	BYTE *from;
	size_t room;                         /* the memory of both, 0: none */
	void *memory;
	unsigned long checked;               /* port_kept_epoch when it was last found right (0: ask again) */
	unsigned long seen, last;            /* the beats it was last marked in use, and its last read that counted */
	unsigned times, changes;             /* how many reads counted, and how often its bytes had changed */
	/* a thread is checking it; a draw, clear or copy wrote its memory lately, so
	   it is read from there; it is given up, and freed once its readers are done */
	int busy, written, retired;
	int alike;                           /* every texel is the first one's word */
};

extern struct port_kept_level const port_kept_nothing;
#define port_kept_none (&port_kept_nothing)
struct port_kept_level const *port_kept_of(struct port_plan_level const *l);

/* the kept level to read L from, NULL for none */
static inline __attribute__((always_inline)) struct port_kept_level const *port_kept_at(struct port_plan_level const *l)
{
	struct port_kept_level const *kept = __atomic_load_n(&l->kept, __ATOMIC_ACQUIRE);
	if (__builtin_expect(!kept, 0))
		kept = port_kept_of(l);
	return kept == port_kept_none ? NULL : kept;
}

void port_kept_ahead(struct port_pixel_plan *plan, struct port_pixel_state const *state);
struct port_kept_level const *port_kept_ask(struct port_plan_level const *l, int ahead);

#endif
