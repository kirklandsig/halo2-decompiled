/* port/speed/host/card_bytes_test.c: a texture's level straight to the bytes a
   graphics card's image takes, a host C test of port/speed/test.py's. It takes
   graphics_texels.c in whole.

   Each level has random bytes, a random kind and size. Its texels are in
   swizzled order (interleaved column and row bits), in rows with padding
   or in compressed blocks that may extend past the edges.
   Its bytes over their divisors must be the numbers
   port_sampler_decode gives, to the bit; no byte past the level may be
   written; and the same texels four together (port_texels_fours) must be each
   texel, the one after it, the one below and the one below and after. A kind
   that has no such bytes, and a divisor one too small, must be refused.

   Argument 1: how many levels; 2: which of the test's random sequences (0, 1, ...). With "time" in
   place of them it prints how long each kind takes a texel, the long way and
   this one.

   Prints "card_bytes: <levels> levels, <texels> texels, <kinds> kinds,
   <refused> refused, <wrong> wrong". */

#include "../../graphics/graphics_texels.c"
#include "test_target.h"
#include <time.h>

static unsigned test_seed = 1;
static unsigned test_random(void)
{
	test_seed = test_seed * 1664525u + 1013904223u;
	return test_seed >> 8;
}

#define TEST_SIDE 512
#define TEST_GUARD_BYTES 16
static BYTE test_memory[2 * (TEST_SIDE + 16) * (TEST_SIDE + 16) * 4];
static DWORD test_palette[256];
static BYTE __attribute__((aligned(16))) test_out[TEST_SIDE * TEST_SIDE * 4 + TEST_GUARD_BYTES];
static BYTE test_fours[TEST_SIDE * TEST_SIDE * 16 + TEST_GUARD_BYTES];
static float test_values[TEST_SIDE * TEST_SIDE * 4];

/* The kinds of texel that can go straight to bytes. BYTES is the size of a texel, 0 for compressed blocks.
   OVER has the divisor of each channel: red, green, blue, alpha. */
static struct { int kind; int bytes; float over[4]; } const test_kinds[] = {
	{ PORT_TEXEL_ARGB8888, 4, { 255, 255, 255, 255 } }, { PORT_TEXEL_XRGB8888, 4, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_ARGB4444, 2, { 15, 15, 15, 15 } }, { PORT_TEXEL_ARGB1555, 2, { 31, 31, 31, 255 } },
	{ PORT_TEXEL_XRGB1555, 2, { 31, 31, 31, 255 } }, { PORT_TEXEL_RGB565, 2, { 31, 63, 31, 255 } },
	{ PORT_TEXEL_Y8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_AY8, 1, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_A8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_A8Y8, 2, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_P8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_DXT1, 0, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_DXT3, 0, { 255, 255, 255, 255 } }, { PORT_TEXEL_DXT5, 0, { 255, 255, 255, 255 } } };
#define TEST_KINDS (sizeof(test_kinds) / sizeof(test_kinds[0]))

/* Set up a WIDTH by HEIGHT texture sampler of kind WHICH. A smaller mip level
   follows the first unless the texture is stored in rows. */
static void test_sampler(struct port_sampler *s, unsigned which, int swizzled, DWORD width, DWORD height)
{
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = test_kinds[which].kind;
	s->bytes = (DWORD)test_kinds[which].bytes;
	s->width = width;
	s->height = height;
	s->depth = 1;
	s->swizzled = swizzled;
	s->linear = !swizzled && s->bytes;
	s->bits = test_memory;
	s->mip_levels = s->linear ? 1 : 2;
	test_levels_in_memory(s, s->bytes ? s->bytes : s->kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (s->linear)
	{
		/* Add up to two words of padding to each row of the only level. */
		s->pitch += test_random() % 3 * 4;
		s->mips[0].pitch = s->pitch;
		s->slice = s->size = s->pitch * height;
		s->mips[0].slice = s->mips[0].size = s->size;
	}
	s->palette = test_random() % 8 ? test_palette : NULL;
}

static double test_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
	return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

/* how long each kind takes a texel, decoded and straight to bytes */
static void test_time(void)
{
	enum { side = 256, texels = side * side, decode_runs = 8, byte_runs = 64 };
	struct port_sampler s;
	unsigned i;
	int k;
	for (i = 0; i < TEST_KINDS; i++)
	{
		double begun, decoded, given;
		test_sampler(&s, i, test_kinds[i].bytes != 0, side, side);
		begun = test_now();
		for (k = 0; k < decode_runs; k++)
			port_sampler_decode(&s, 0, 0, test_values);
		decoded = test_now();
		for (k = 0; k < byte_runs; k++)
			port_sampler_bytes(&s, 0, 0, test_kinds[i].over, test_out);
		given = test_now();
		printf("kind %d: decoded %.2f ns a texel, straight to bytes %.2f\n", test_kinds[i].kind,
			(decoded - begun) / decode_runs / texels, (given - decoded) / byte_runs / texels);
	}
}

/* Fill the 16 bytes after the output before conversion. test_guard_broken checks them afterward. */
static void test_guard(BYTE *past)
{
	memset(past, 0x5a, TEST_GUARD_BYTES);
}

static int test_guard_broken(BYTE const *past)
{
	unsigned k;
	for (k = 0; k < TEST_GUARD_BYTES; k++)
		if (past[k] != 0x5a)
			return 1;
	return 0;
}

/* Checks that dividing each output byte by its channel's divisor gives
   the exact float from port_sampler_decode. Returns true if conversion
   fails, a float differs in any bit, or the bytes past the output change. */
static int test_bytes_wrong(struct port_sampler const *s, unsigned which, DWORD level, DWORD face, size_t texels)
{
	int wrong;
	size_t k;
	test_guard(test_out + 4 * texels);
	wrong = !port_sampler_bytes(s, level, face, test_kinds[which].over, test_out);
	port_sampler_decode(s, level, face, test_values);
	for (k = 0; k < 4 * texels; k++)
	{
		float value = (float)test_out[k] / test_kinds[which].over[k & 3];
		wrong |= memcmp(&value, &test_values[k], sizeof(value)) != 0;
	}
	return wrong | test_guard_broken(test_out + 4 * texels);
}

/* Returns true if a group of four texels is wrong or the bytes past the output change.
   Each group contains the texel, its right neighbor, the one below it and the
   one diagonally below and to the right. Both coordinates wrap at the edges. */
static int test_fours_wrong(DWORD width, DWORD height)
{
	size_t const texels = (size_t)width * height;
	DWORD x, y;
	test_guard(test_fours + 16 * texels);
	port_texels_fours((uint32_t const *)(void const *)test_out, width, height, test_fours);
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			BYTE const *four = test_fours + 16 * ((size_t)y * width + x);
			DWORD after = (x + 1) % width, below = (y + 1) % height;
			if (memcmp(four, test_out + 4 * (y * width + x), 4) || memcmp(four + 4, test_out + 4 * (y * width + after), 4) ||
				memcmp(four + 8, test_out + 4 * (below * width + x), 4) ||
				memcmp(four + 12, test_out + 4 * (below * width + after), 4))
				return 1;
		}
	return test_guard_broken(test_fours + 16 * texels);
}

int main(int argc, char **argv)
{
	unsigned long levels = 0, refused = 0, wrong = 0, wanted = argc > 1 ? strtoul(argv[1], NULL, 10) : 3000;
	unsigned long long texels = 0;
	unsigned kinds = 0, i;
	for (i = 0; i < sizeof(test_memory); i++)
		test_memory[i] = (BYTE)test_random();
	for (i = 0; i < 256; i++)
		test_palette[i] = test_random() << 16 ^ test_random();
	if (argc > 1 && !strcmp(argv[1], "time"))
	{
		test_time();
		return 0;
	}
	if (argc > 2)
		test_seed = 7919u * (unsigned)strtoul(argv[2], NULL, 10) + 1;
	for (; levels < wanted; levels++)
	{
		struct port_sampler s;
		unsigned which = test_random() % TEST_KINDS;
		int const swizzled = test_kinds[which].bytes && test_random() % 3;
		int const power_of_two_dimensions = swizzled || !test_kinds[which].bytes;
		DWORD width = power_of_two_dimensions ? 1u << test_random() % 9 : 1 + test_random() % 200;
		DWORD height = power_of_two_dimensions ? 1u << test_random() % 9 : 1 + test_random() % 60, level, face;
		float other[4];
		test_sampler(&s, which, swizzled, width, height);
		level = test_random() % s.mip_levels;
		/* six faces, 4 KB apart, now and then */
		face = test_random() % 4 ? 0 : test_random() % 6;
		s.face_bytes = 4096;
		if (level)
			width = s.mips[1].width, height = s.mips[1].height;
		memcpy(other, test_kinds[which].over, sizeof(other));
		other[test_random() % 4] -= 1.0f;
		int level_wrong = port_sampler_bytes(&s, level, face, other, test_out);
		refused += !level_wrong;
		level_wrong |= test_bytes_wrong(&s, which, level, face, (size_t)width * height);
		level_wrong |= test_fours_wrong(width, height);
		texels += (size_t)width * height;
		kinds |= 1u << which;
		wrong += level_wrong != 0;
		/* what has no such bytes: a volume, a depth, a pair of bytes */
		s.volume = 1;
		int accepted = port_sampler_bytes(&s, 0, 0, test_kinds[which].over, test_out) != 0;
		s.volume = 0;
		s.kind = test_random() % 2 ? PORT_TEXEL_DEPTH24 : PORT_TEXEL_PAIR + (int)(test_random() % 16);
		accepted += port_sampler_bytes(&s, 0, 0, test_kinds[0].over, test_out) != 0;
		wrong += accepted;
		refused += 2 - accepted;
	}
	printf("card_bytes: %lu levels, %llu texels, %u kinds, %lu refused, %lu wrong\n", levels, texels,
		(unsigned)__builtin_popcount(kinds), refused, wrong);
	return wrong != 0;
}
