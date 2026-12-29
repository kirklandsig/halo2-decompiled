/* port/graphics/host/decode_test.c: a host test that test.py runs to compare a texture's texels as bytes
   (graphics_texels.c's port_sampler_decode_bytes) with the same texels as values
   (port_sampler_decode, the software path's reads).

   Random bytes are read as every format, swizzled and in rows, as flat textures,
   cube maps and a volume's first slice, at every level, with sizes that are no power
   of two among them. A byte divided by its channel's steps has to be the value, bit
   for bit; a format with no such bytes must say so and write nothing. The two images
   made for the card, texel by texel and in groups of four, must hold these texels.
   The counts follow on a line of their own, with each method's total time for all
   formats divided by the number of texels in formats that have such bytes.

   Start at main. It checks individual compressed texel reads and how flat and
   volume reads blend mip levels. Then random_textures calls check_level for
   each face of each level. The last checks cover changes to a palette or an
   index and the limits of the two byte readers. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"
#include "../graphics_plan.h"

#define TEST_NAME "decode"
#include "host_test.h"

#define TEST_TEXTURES 1800        /* (a fixed seed: every run the same) */
#define TEST_BYTES (4u << 20)     /* room for six faces of the largest side, with their levels */
#define TEST_SIDE 256

/* The formats by their code in a texture's format word. enum port_texel_kind in graphics_plan.h says what each code is.
   Each has its channels' steps (0: it has no such bytes), a texel's or a block's bytes, and whether its texels lie
   in rows. */
static struct test_format
{
	DWORD format;
	int red, green, blue, alpha;
	DWORD bytes;
	int linear;
} const test_formats[] = {
	{ 0x06, 255, 255, 255, 255, 4, 0 }, { 0x12, 255, 255, 255, 255, 4, 1 }, { 0x07, 255, 255, 255, 255, 4, 0 },
	{ 0x1e, 255, 255, 255, 255, 4, 1 }, { 0x04, 15, 15, 15, 15, 2, 0 }, { 0x1d, 15, 15, 15, 15, 2, 1 },
	{ 0x02, 31, 31, 31, 255, 2, 0 }, { 0x10, 31, 31, 31, 255, 2, 1 }, { 0x03, 31, 31, 31, 255, 2, 0 },
	{ 0x1c, 31, 31, 31, 255, 2, 1 }, { 0x05, 31, 63, 31, 255, 2, 0 }, { 0x11, 31, 63, 31, 255, 2, 1 },
	{ 0x00, 255, 255, 255, 255, 1, 0 }, { 0x13, 255, 255, 255, 255, 1, 1 }, { 0x01, 255, 255, 255, 255, 1, 0 },
	{ 0x1b, 255, 255, 255, 255, 1, 1 }, { 0x19, 255, 255, 255, 255, 1, 0 }, { 0x1f, 255, 255, 255, 255, 1, 1 },
	{ 0x1a, 255, 255, 255, 255, 2, 0 }, { 0x20, 255, 255, 255, 255, 2, 1 }, { 0x0b, 255, 255, 255, 255, 1, 0 },
	{ 0x0c, 255, 255, 255, 255, 8, 0 }, { 0x0e, 255, 255, 255, 255, 16, 0 }, { 0x0f, 255, 255, 255, 255, 16, 0 },
	{ 0x28, 0, 0, 0, 0, 2, 0 }, { 0x17, 0, 0, 0, 0, 2, 1 }, { 0x2e, 0, 0, 0, 0, 4, 0 },
};
#define TEST_FORMATS ((int)(sizeof(test_formats) / sizeof(test_formats[0])))

/* Identify the test formats stored in 4 by 4 blocks independently of the device's format table. */
static int uses_compressed_blocks(DWORD format)
{
	return format >= 0x0c && format <= 0x0f;
}

/* Fill in a level's pitch, size and slice from its width and height, with a depth of 1. Return the bytes of one slice. */
static DWORD lay_out_level(struct test_format const *f, struct port_sampler_level *level)
{
	int const blocks = uses_compressed_blocks(f->format);
	level->pitch = (blocks ? (level->width + 3) / 4 : level->width) * f->bytes;
	level->size = level->slice = level->pitch * (blocks ? (level->height + 3) / 4 : level->height);
	level->depth = 1;
	return level->size;
}

/* The four texels a filtered read weighs, side by side: each with the one
   after it and the two below, the texture taken to repeat. */
static void pack_texel_fours(uint32_t const *bytes, DWORD width, DWORD height, uint32_t *out)
{
	DWORD x, y;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			DWORD const after = (x + 1) % width, below = (y + 1) % height;
			*out++ = bytes[y * width + x];
			*out++ = bytes[y * width + after];
			*out++ = bytes[below * width + x];
			*out++ = bytes[below * width + after];
		}
}

/* 1 where a level's images, of bytes and of fours, are made of its texels BYTES, and nothing is written past them,
   where the next face or level may start */
static int test_image(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4], uint32_t const *bytes)
{
	static uint32_t wanted[4 * TEST_SIDE * TEST_SIDE], made[4 * TEST_SIDE * TEST_SIDE + 1];
	DWORD const width = s->mips[level].width, height = s->mips[level].height;
	size_t const count = (size_t)width * height;
	memset(made, 0xa5, (count + 1) * sizeof(*made));
	if (!port_vulkan_texture_level(s, level, face, divisors, 0, (BYTE *)made) || made[count] != 0xa5a5a5a5u ||
		memcmp(made, bytes, count * sizeof(*made)))
		return 0;
	pack_texel_fours(bytes, width, height, wanted);
	memset(made, 0xa5, (4 * count + 1) * sizeof(*made));
	return port_vulkan_texture_level(s, level, face, divisors, 1, (BYTE *)made) && made[4 * count] == 0xa5a5a5a5u &&
		!memcmp(made, wanted, 4 * count * sizeof(*made));
}

static float const byte_divisors[4] = { 255, 255, 255, 255 };

/* 1 where a texture whose palette and then a texel change between its three fillings is filled anew each time, and
   the fillings made before stay as they were: the card may not have taken them yet */
static int test_rewrite(void)
{
	struct port_sampler s;
	DWORD palette[PORT_PALETTE_ENTRIES] = { 0xff112233, 0xff445566 };
	BYTE indices[4] = { 0, 1, 1, 0 };
	uint32_t images[3][16], wanted[3][16], texels[4];
	int i, k;
	memset(&s, 0, sizeof(s));
	s.bits = indices;
	s.palette = palette;
	s.kind = port_sampler_kind_of(0x0b);
	s.swizzled = s.bytes = s.depth = 1;
	s.width = s.height = 2;
	for (i = 0; i < 3; i++)
	{
		if (i == 1)
			palette[0] ^= 0xff;
		if (i == 2)
			indices[0] = 1;
		for (k = 0; k < 4; k++)      /* (red first) */
		{
			DWORD const c = palette[indices[k]];
			texels[k] = (c & 0xff00ff00u) | (c >> 16 & 0xff) | (c & 0xff) << 16;
		}
		pack_texel_fours(texels, 2, 2, wanted[i]);
		if (!port_vulkan_texture_level(&s, 0, 0, byte_divisors, 1, (BYTE *)images[i]))
			return 0;
	}
	return !memcmp(images, wanted, sizeof(images)) && images[0][0] != images[1][0] && images[1][0] != images[2][0];
}

/* What the random textures came to. A level counts once for each of its faces.
   levels: all of them. refused: those that port_sampler_decode_bytes refused, in formats without such bytes.
   untouched: of these, the ones where nothing was written. past: those written past the last texel.
   decoded_faces: those read as bytes. different: of these, the ones whose images for the card are wrong.
   texels: those in formats with such bytes. seen: the textures of each format.
   wrong: for each format, the texels that differ or were not read. For a format without such bytes, the
   levels that a reader did not refuse. */
static struct
{
	unsigned long long texels, wrong[TEST_FORMATS], levels, refused, untouched, past;
	unsigned long seen[TEST_FORMATS], decoded_faces, different;
	double values_seconds, bytes_seconds;
} sums;
static BYTE *memory;
static DWORD palette[PORT_PALETTE_ENTRIES];
static float *values;
static uint32_t *bytes;

/* a texture of the format: a random size, its levels, faces or slices, somewhere in the memory */
static void random_texture(struct test_format const *f, struct port_sampler *s)
{
	int const blocks = uses_compressed_blocks(f->format);
	DWORD at = 0, level, faces, k;
	memset(s, 0, sizeof(*s));
	/* some of the memory anew, blocks of two like colours among it */
	for (k = 0; k < TEST_BYTES / 256; k++)
		((DWORD *)(void *)memory)[test_next() % (TEST_BYTES / 4)] = test_next() % 8 ? test_next() : 0x84108410u;
	for (k = 0; k < PORT_PALETTE_ENTRIES; k++)
		palette[k] = test_next();
	s->on = 1;
	s->kind = port_sampler_kind_of(f->format);
	s->format = f->format;
	s->bytes = blocks ? 0 : f->bytes;
	s->linear = f->linear;
	s->swizzled = !f->linear && !blocks;
	s->palette = test_next() % 16 ? palette : NULL;
	s->shadow_function = PORT_SHADOW_RAW;
	s->cube = test_next() % 4 == 0;
	faces = s->cube ? 6 : 1;
	s->width = 1u << (test_next() % 9);
	s->height = s->cube ? s->width : 1u << (test_next() % 9);
	if (!s->swizzled && test_next() % 2)
	{
		/* for rows and blocks, a size that need not be a power of two */
		s->width = 1 + test_next() % TEST_SIDE;
		s->height = s->cube ? s->width : 1 + test_next() % TEST_SIDE;
	}
	/* Leave volume clear even at depth 4 so the flat read takes slice 0. */
	s->depth = s->swizzled && !s->cube && s->width * s->height <= 4096 && test_next() % 4 == 0 ? 4 : 1;
	s->mip_levels = s->linear || s->depth > 1 ? 1 : 1 + test_next() % 6;
	for (level = 0; level < s->mip_levels; level++)
	{
		struct port_sampler_level *l = &s->mips[level];
		l->width = s->width >> level ? s->width >> level : 1;
		l->height = s->height >> level ? s->height >> level : 1;
		l->offset = at;
		at += lay_out_level(f, l) * s->depth;
		l->depth = s->depth;
	}
	s->pitch = s->mips[0].pitch;
	s->size = s->mips[0].size;
	s->slice = s->mips[0].slice;
	s->face_bytes = at;
	s->bits = memory + (test_next() % (TEST_BYTES - at * faces - 4) & ~3u);
}

/* Compare the bytes for one face of one level with the software reader's
   values and check both images made for the card. For a format without a
   byte representation, check that both byte readers refuse it and leave
   the output untouched. Record the results and decoding times in sums. */
static void check_level(int which, struct port_sampler const *s, DWORD level, DWORD face)
{
	struct test_format const *f = &test_formats[which];
	float const divisors[4] = { f->red, f->green, f->blue, f->alpha };
	DWORD k;
	int i;
	DWORD const count = s->mips[level].width * s->mips[level].height;
	double values_start = test_seconds(), values_end, bytes_start;
	int got;
	port_sampler_decode(s, level, face, values);
	values_end = test_seconds();
	memset(bytes, 0xa5, (count + 1) * sizeof(*bytes));
	bytes_start = test_seconds();
	got = port_sampler_decode_bytes(s, level, face, bytes);
	sums.bytes_seconds += test_seconds() - bytes_start;
	sums.values_seconds += values_end - values_start;
	sums.levels++;
	sums.past += bytes[count] != 0xa5a5a5a5u;
	if (!f->red)
	{
		if (got || port_sampler_bytes(s, level, face, byte_divisors, (BYTE *)bytes))
			sums.wrong[which]++;
		sums.refused += !got;
		for (k = 0; k <= count && bytes[k] == 0xa5a5a5a5u; k++)
			;
		sums.untouched += !got && k == count + 1;
		return;
	}
	sums.texels += count;
	if (!got)
	{
		sums.wrong[which] += count;
		return;
	}
	sums.decoded_faces++;
	if (!test_image(s, level, face, divisors, bytes))
	{
		sums.different++;
		printf("format 0x%lx, level %lu, face %lu differs\n", (unsigned long)s->format,
			(unsigned long)level, (unsigned long)face);
	}
	for (k = 0; k < count; k++)
		for (i = 0; i < 4; i++)
		{
			float const value = (float)((bytes[k] >> (8 * i)) & 0xff) / divisors[i];
			if (memcmp(&value, &values[4 * k + (DWORD)i], sizeof(value)) != 0)
			{
				sums.wrong[which]++;
				break;
			}
		}
}

static void random_textures(void)
{
	int n, i;
	for (n = 0; n < TEST_TEXTURES; n++)
	{
		int const which = n % TEST_FORMATS;
		struct port_sampler s;
		DWORD level, face;
		random_texture(&test_formats[which], &s);
		sums.seen[which]++;
		for (level = 0; level < s.mip_levels; level++)
			for (face = 0; face < (s.cube ? 6u : 1u); face++)
				check_level(which, &s, level, face);
	}
	for (i = 0, n = 0; i < TEST_FORMATS; i++)
		if (sums.wrong[i] || !sums.seen[i])
		{
			printf("format 0x%lx: %llu texels differ in %lu textures\n", (unsigned long)test_formats[i].format, sums.wrong[i],
				sums.seen[i]);
			n++;
		}
	test_check("every format's texels, at every level, face and first slice, are the values' own steps",
		n == 0 && sums.texels > 1000000);
	test_check("depths and signed pairs have none, and say so with nothing written",
		sums.refused > 0 && sums.refused == sums.untouched);
	test_check("nothing is written past a level's last texel", sums.past == 0);
	test_check("the images of bytes and of fours hold the same texels",
		sums.decoded_faces == sums.levels - sums.refused && !sums.different);
}

static uint32_t const refusal_marker = 0x5a5a5a5au;

/* Return true if both readers refuse the texture and each leaves the first word intact. */
static int both_readers_refuse(struct port_sampler const *s)
{
	bytes[0] = refusal_marker;
	return !port_sampler_decode_bytes(s, 0, 0, bytes) && bytes[0] == refusal_marker &&
		!port_sampler_bytes(s, 0, 0, byte_divisors, (BYTE *)bytes) && bytes[0] == refusal_marker;
}

/* Which textures each byte reader refuses. The last case, a swizzled level seven
   texels wide, is read by port_sampler_decode_bytes alone. */
static void byte_reader_limits(void)
{
	struct port_sampler s = { 0 };
	s.kind = port_sampler_kind_of(0x12);
	s.bytes = 4;
	s.bits = memory;
	s.width = 4097;
	s.height = 1;
	s.pitch = s.width * s.bytes;
	s.mip_levels = 1;
	bytes[0] = refusal_marker;
	test_check("a level wider than 4,096 texels is left to the other way",
		!port_sampler_decode_bytes(&s, 0, 0, bytes) && bytes[0] == refusal_marker);
	s.width = 4;
	s.volume = 1;
	test_check("so is a volume", both_readers_refuse(&s));
	s.volume = 0;
	s.signs = 1;
	test_check("and a texture with a part under the colour sign", both_readers_refuse(&s));
	s.signs = 0;
	s.swizzled = 1;
	s.width = s.mips[0].width = 7;
	s.height = s.mips[0].height = 3;
	test_check("a swizzled width that is no power of two is read too, by the call that knows the divisors",
		!port_sampler_bytes(&s, 0, 0, byte_divisors, (BYTE *)bytes) && port_sampler_decode_bytes(&s, 0, 0, bytes) &&
		test_image(&s, 0, 0, byte_divisors, bytes));
}

/* Compare every individual DXT read with the block decoder, including the short right and bottom edges. */
static void test_block_reads(void)
{
	static int const kinds[] = { PORT_TEXEL_DXT1, PORT_TEXEL_DXT3, PORT_TEXEL_DXT5 };
	struct port_sampler s = { 0 };
	unsigned i, x, y, wrong = 0;
	float level[7 * 7 * 4], texel[4];
	s.width = s.height = 7;
	s.mip_levels = 1;
	s.bits = memory;
	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
	{
		s.kind = kinds[i];
		s.pitch = s.kind == PORT_TEXEL_DXT1 ? 16 : 32;
		port_sampler_decode(&s, 0, 0, level);
		for (y = 0; y < s.height; y++)
			for (x = 0; x < s.width; x++)
			{
				port_texel(&s, x, y, texel);
				wrong += memcmp(texel, level + 4 * (y * s.width + x), sizeof(texel)) != 0;
			}
	}
	test_check("individual DXT reads agree with whole blocks up to both edges", !wrong);
}

/* Sample two one-texel levels so only the level and blend weight can affect the result. */
static void test_mip_weights(void)
{
	static BYTE const levels[] = { 0, 255 };
	static float const lod[] = { -1.0f, 0.0f, 0.25f, 1.0f, 1.5f, 2.0f };
	static float const expected[] = { 0.0f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f };
	struct port_pixel_state state = { 0 };
	struct port_pixel_counts counts = { 0 };
	struct port_sampler *s = &state.samplers[0];
	float flat[4], volume[4];
	unsigned i, wrong = 0;
	state.counts = &counts;
	s->bits = levels;
	s->kind = PORT_TEXEL_Y8;
	s->bytes = s->width = s->height = s->depth = s->pitch = s->slice = 1;
	s->mip_levels = 2;
	s->mips[1] = (struct port_sampler_level){
		.offset = 1, .width = 1, .height = 1, .pitch = 1, .size = 1, .depth = 1, .slice = 1
	};
	s->mip_filter = D3DTEXF_LINEAR;
	for (i = 0; i < sizeof(lod) / sizeof(lod[0]); i++)
	{
		port_sample_lod(&state, s, 0, 0, 0, lod[i], flat);
		port_sample_volume(&state, s, 0, 0, 0, lod[i], volume);
		wrong += flat[0] != expected[i] || memcmp(flat, volume, sizeof(flat)) != 0;
	}
	test_check("flat and volume reads blend only between available mip levels", !wrong && counts.mip_weighed == 2);
	s->mip_filter = D3DTEXF_POINT;
	port_sample_lod(&state, s, 0, 0, 0, 0.25f, flat);
	port_sample_volume(&state, s, 0, 0, 0, 0.25f, volume);
	test_check("point mip filtering skips the blend", flat[0] == 0 && volume[0] == 0 && counts.mip_weighed == 2);
}

/* Only the lower right texel of the second face is white. Its weights are 1/4 across and 3/4 down.
   Read the same bytes as two volume slices, with 1/4 of the first (all white) slice. */
static void test_filter_weights(void)
{
	static BYTE const texels[] = { 255, 255, 255, 255, 0, 0, 0, 255 };
	struct port_pixel_state state = { 0 };
	struct port_sampler *s = &state.samplers[0];
	float flat[4], volume[4];
	s->bits = texels;
	s->kind = PORT_TEXEL_Y8;
	s->bytes = s->mip_levels = 1;
	s->width = s->height = s->pitch = 2;
	s->face_bytes = s->slice = 4;
	s->cube = 1;
	s->mag_filter = D3DTEXF_LINEAR;
	s->min_filter = D3DTEXF_POINT;
	port_sample_lod(&state, s, s->face_bytes, 0.375f, 0.625f, NAN, flat);
	test_check("a NaN level magnifies the selected cube face", flat[0] == 3.0f / 16 && flat[3] == 1);
	port_sample_lod(&state, s, s->face_bytes, 0.375f, 0.625f, 0.5f, flat);
	test_check("a positive level uses the minifying filter even on level zero", flat[0] == 0);
	s->cube = 0;
	s->depth = 2;
	port_sample3(s, 0.75f, 1.25f, 1.25f, 1, volume);
	test_check("a volume blends across and down before blending slices", volume[0] == 25.0f / 64 && volume[3] == 1);
}

int main(void)
{
	int n;
	memory = malloc(TEST_BYTES);
	values = malloc(TEST_SIDE * TEST_SIDE * 4 * sizeof(float));
	bytes = malloc((TEST_SIDE * TEST_SIDE + 1) * sizeof(*bytes));
	if (!memory || !values || !bytes)
		return 2;
	for (n = 0; n < (int)(TEST_BYTES / 4); n++)
		((DWORD *)(void *)memory)[n] = test_next();
	test_block_reads();
	test_mip_weights();
	test_filter_weights();
	random_textures();
	test_check("palette and index writes change only the next filling", test_rewrite());
	byte_reader_limits();
	printf("random textures %d, %llu levels and faces, %lu packed, %llu texels: %.1f ns a texel as values, %.1f as bytes\n",
		TEST_TEXTURES, sums.levels, sums.decoded_faces, sums.texels, 1e9 * sums.values_seconds / (double)sums.texels,
		1e9 * sums.bytes_seconds / (double)sums.texels);
	return test_done();
}
