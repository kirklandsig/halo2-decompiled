/* port/speed/host/bytes_test.c: a texture's level straight to the bytes a
   graphics card's image takes (graphics_pixel.c, "a whole level as bytes"),
   a host C test of port/speed/test.py's. It takes graphics_pixel.c in whole
   (the things of other files it reads are here).

   Each level has random bytes, a random kind and size: in the swizzled
   order, in rows with room between them, or in compressed blocks, whose
   last ones may lie half outside. Its bytes over their divisors must be
   the numbers port_sampler_decode gives, to the bit; no byte past the level
   may be written; and the same texels four together (port_texels_fours)
   must be each texel, the one after it, the one below and the one below and
   after. A kind that has no such bytes, and divisors of another kind, must
   be refused.

   Prints "bytes: <levels> levels, <texels> texels, <kinds> kinds, <refused>
   refused, <wrong> wrong". With "time" it prints how long each kind takes a
   texel, the long way and this one. */

#include "../../graphics/graphics_pixel.c"
#include "../../runtime/host_faults.h"
#include <time.h>

/* the other files' parts */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
struct port_graphics_state port_graphics;
struct port_target_counts port_target_counts;
unsigned long port_memory_epoch = 1;
unsigned long port_visibility_serial(void) { return 0; }
void port_graphics_note(char const *text) { (void)text; }
int PORT_HOST_CALL port_host_fault_stack(void) { return 0; }
void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name) { (void)length; (void)name; return NULL; }
int PORT_HOST_CALL port_host_code_memory_free(void *address) { (void)address; return 0; }
void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name) { (void)length; (void)name; return NULL; }
int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run) { (void)at; (void)length; (void)run; return -1; }

static unsigned test_seed = 1;
static unsigned test_random(void)
{
	test_seed = test_seed * 1664525u + 1013904223u;
	return test_seed >> 8;
}

#define TEST_SIDE 512
static BYTE test_memory[2 * (TEST_SIDE + 16) * (TEST_SIDE + 16) * 4];
static DWORD test_palette[256];
static BYTE __attribute__((aligned(16))) test_out[TEST_SIDE * TEST_SIDE * 4 + 16];
static BYTE test_fours[TEST_SIDE * TEST_SIDE * 16 + 16];
static float test_values[TEST_SIDE * TEST_SIDE * 4];

/* the kinds with bytes, and what each channel is over */
static struct { int kind; int bytes; float over[4]; } const test_kinds[] = {
	{ PORT_TEXEL_ARGB8888, 4, { 255, 255, 255, 255 } }, { PORT_TEXEL_XRGB8888, 4, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_ARGB4444, 2, { 15, 15, 15, 15 } }, { PORT_TEXEL_ARGB1555, 2, { 31, 31, 31, 255 } },
	{ PORT_TEXEL_XRGB1555, 2, { 31, 31, 31, 255 } }, { PORT_TEXEL_RGB565, 2, { 31, 63, 31, 255 } },
	{ PORT_TEXEL_Y8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_AY8, 1, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_A8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_A8Y8, 2, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_P8, 1, { 255, 255, 255, 255 } }, { PORT_TEXEL_DXT1, 0, { 255, 255, 255, 255 } },
	{ PORT_TEXEL_DXT3, 0, { 255, 255, 255, 255 } }, { PORT_TEXEL_DXT5, 0, { 255, 255, 255, 255 } } };
#define TEST_KINDS (sizeof(test_kinds) / sizeof(test_kinds[0]))

/* a sampler of one level and a smaller one behind it, WIDTH by HEIGHT */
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
	s->pitch = s->bytes ? width * s->bytes : (width + 3) / 4 * (s->kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (s->linear)
		s->pitch += test_random() % 3 * 4;
	s->size = s->pitch * (s->bytes ? height : (height + 3) / 4);
	s->mips[0].width = width;
	s->mips[0].height = height;
	s->mips[0].pitch = s->pitch;
	s->mips[0].size = s->size;
	s->mip_levels = 1;
	if (!s->linear)
	{
		s->mips[1].offset = s->size;
		s->mips[1].width = width > 1 ? width / 2 : 1;
		s->mips[1].height = height > 1 ? height / 2 : 1;
		s->mips[1].depth = 1;
		s->mips[1].pitch = s->bytes ? s->mips[1].width * s->bytes :
			(s->mips[1].width + 3) / 4 * (s->kind == PORT_TEXEL_DXT1 ? 8 : 16);
		s->mips[1].size = s->mips[1].pitch * (s->bytes ? s->mips[1].height : (s->mips[1].height + 3) / 4);
		s->mip_levels = 2;
	}
	s->palette = test_random() % 8 ? test_palette : NULL;
}

static double test_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
	return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

int main(int argc, char **argv)
{
	unsigned long levels = 0, refused = 0, wrong = 0, wanted = argc > 1 ? strtoul(argv[1], NULL, 10) : 3000;
	unsigned long long texels_all = 0;
	unsigned kinds = 0, i;
	struct port_sampler s;
	for (i = 0; i < sizeof(test_memory); i++)
		test_memory[i] = (BYTE)test_random();
	for (i = 0; i < 256; i++)
		test_palette[i] = test_random() << 16 ^ test_random();
	if (argc > 1 && !strcmp(argv[1], "time"))
	{
		for (i = 0; i < TEST_KINDS; i++)
		{
			double a, b, c;
			int k;
			test_sampler(&s, i, test_kinds[i].bytes != 0, 256, 256);
			a = test_now();
			for (k = 0; k < 8; k++)
				port_sampler_decode(&s, 0, 0, test_values);
			b = test_now();
			for (k = 0; k < 64; k++)
				port_sampler_bytes(&s, 0, 0, test_kinds[i].over, test_out);
			c = test_now();
			printf("kind %d: decoded %.2f ns a texel, straight to bytes %.2f\n", test_kinds[i].kind, (b - a) / 8 / 65536,
				(c - b) / 64 / 65536);
		}
		return 0;
	}
	if (argc > 2)
		test_seed = 7919u * (unsigned)strtoul(argv[2], NULL, 10) + 1;
	while (levels < wanted)
	{
		unsigned which = test_random() % TEST_KINDS;
		int swizzled = test_kinds[which].bytes && test_random() % 3, bad = 0;
		DWORD width = swizzled || !test_kinds[which].bytes ? 1u << test_random() % 9 : 1 + test_random() % 200;
		DWORD height = swizzled || !test_kinds[which].bytes ? 1u << test_random() % 9 : 1 + test_random() % 60, x, y;
		DWORD level, face;
		float other[4];
		size_t texels, k;
		test_sampler(&s, which, swizzled, width, height);
		level = test_random() % s.mip_levels;
		/* six faces, 4 KB apart, now and then */
		face = test_random() % 4 ? 0 : test_random() % 6;
		s.face_bytes = 4096;
		if (level)
			width = s.mips[1].width, height = s.mips[1].height;
		texels = (size_t)width * height;
		memset(test_out + 4 * texels, 0x5a, 16);
		memcpy(other, test_kinds[which].over, sizeof(other));
		other[test_random() % 4] -= 1.0f;
		if (port_sampler_bytes(&s, level, face, other, test_out))
			bad = 1;
		else
			refused++;
		if (!port_sampler_bytes(&s, level, face, test_kinds[which].over, test_out))
			bad = 1;
		port_sampler_decode(&s, level, face, test_values);
		for (k = 0; k < 4 * texels; k++)
		{
			float value = (float)test_out[k] / test_kinds[which].over[k & 3];
			if (memcmp(&value, &test_values[k], sizeof(value)) != 0)
				bad = 1;
		}
		for (k = 0; k < 16; k++)
			if (test_out[4 * texels + k] != 0x5a)
				bad = 1;
		memset(test_fours + 16 * texels, 0x5a, 16);
		port_texels_fours((uint32_t const *)(void const *)test_out, width, height, test_fours);
		for (y = 0; y < height; y++)
			for (x = 0; x < width; x++)
			{
				BYTE const *four = test_fours + 16 * ((size_t)y * width + x);
				DWORD after = (x + 1) % width, below = (y + 1) % height;
				if (memcmp(four, test_out + 4 * (y * width + x), 4) || memcmp(four + 4, test_out + 4 * (y * width + after), 4) ||
					memcmp(four + 8, test_out + 4 * (below * width + x), 4) ||
					memcmp(four + 12, test_out + 4 * (below * width + after), 4))
					bad = 1;
			}
		for (k = 0; k < 16; k++)
			if (test_fours[16 * texels + k] != 0x5a)
				bad = 1;
		levels++;
		texels_all += texels;
		kinds |= 1u << which;
		wrong += (unsigned long)bad;
		/* what has no such bytes: a volume, a depth, a pair of bytes */
		s.volume = 1;
		wrong += (unsigned long)(port_sampler_bytes(&s, 0, 0, test_kinds[which].over, test_out) != 0);
		s.volume = 0;
		s.kind = test_random() % 2 ? PORT_TEXEL_DEPTH24 : PORT_TEXEL_PAIR + (int)(test_random() % 16);
		memcpy(other, test_kinds[0].over, sizeof(other));
		wrong += (unsigned long)(port_sampler_bytes(&s, 0, 0, other, test_out) != 0);
		refused += 2;
	}
	printf("bytes: %lu levels, %llu texels, %u kinds, %lu refused, %lu wrong\n", levels, texels_all,
		(unsigned)__builtin_popcount(kinds), refused, wrong);
	return wrong != 0;
}
