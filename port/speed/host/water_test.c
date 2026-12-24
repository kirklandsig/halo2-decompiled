/* port/speed/host/water_test.c: the water's texture mode, 6, and its
   texture of pairs of bytes, in the software path (graphics_pixel.c, "the
   water"), a host C test of port/speed/test.py's. It takes
   graphics_pixel.c in whole and links with graphics_raster.c (the things
   of other files they read are here).

   Each draw is a rectangle whose stage 0 reads a texture of pairs (the
   parts signed or not by the stage's colour sign, in the swizzled order or
   in rows) and whose stages 1 to 3 are each of mode 6 or, stage 1 apart,
   read nothing: random numbers on each stage, stages 2 and 3 fed by any
   stage before them, each stage reading a texture of random colours. The
   pixel gives one stage's texel as it is. What it must be is worked out
   here from the rule alone, in double, with this file's own reading of a
   texel: the stage's place, moved by the feeding texel's two parts through
   the stage's four numbers. A pixel whose place is within a hair of a
   texel's edge, on its own stage or one it is fed by, is passed over and
   counted.

   The draws go into the queue, and right after each one its stages'
   numbers are set to others: a draw must keep the numbers it was queued
   with. Sixteen draws, each with textures of its own, are waited for at
   once.

   Prints "water: <draws> draws, <pixels> pixels, <passed> passed over,
   <signed> of them of signed pairs, <fed> fed by a stage of mode 6, <wrong> wrong". */

#include "../../graphics/graphics_pixel.c"
#include "../../runtime/host_faults.h"

/* the other files' parts */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
struct port_graphics_state port_graphics;
struct port_target_counts port_target_counts;
unsigned long port_memory_epoch = 1;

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
	(void)length;
	(void)name;
	return NULL;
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

/* the textures' memory, at this physical address */
#define TEST_PHYSICAL 0x100000u
#define TEST_ROOM (4u * 65536u)      /* a draw's four textures */
#define TEST_WAITING 16              /* the draws between two waits */
static BYTE __attribute__((aligned(4096))) test_memory[TEST_WAITING * TEST_ROOM];

void *port_video_pointer(DWORD physical)
{
	return test_memory + (physical - TEST_PHYSICAL);
}

/* a texture's one level, and its texels' bits: the pairs 16, the colours 32 */
int port_format_bits(DWORD format)
{
	return format == 0x28 || format == 0x17 ? 16 : 32;
}

int port_format_linear(DWORD format)
{
	return format == 0x17;
}

int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	DWORD format = (container->Format >> 8) & 0xff;
	if (face || level)
		return 0;
	memset(out, 0, sizeof(*out));
	out->width = container->Size ? (container->Size & 0xfff) + 1 : 1u << ((container->Format >> 20) & 15);
	out->height = container->Size ? ((container->Size >> 12) & 0xfff) + 1 : 1u << ((container->Format >> 24) & 15);
	out->depth = 1;
	out->pitch = container->Size ? ((container->Size >> 24) + 1) * 64 : out->width * port_format_bits(format) / 8;
	out->slice = out->size = out->pitch * out->height;
	return 1;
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

#define TEST_WIDTH 96
#define TEST_HEIGHT 64
#define TEST_NEAR 0.002   /* of a texel: as near an edge as the pixel stage's single precision can stand from the double here */

struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	DWORD expected[TEST_WIDTH * TEST_HEIGHT];
	BYTE known[TEST_WIDTH * TEST_HEIGHT];
	int is_signed, fed;    /* is_signed: the colour sign's top four bits */
};
static struct test_draw test_draws[TEST_WAITING];

/* the textures: stage 0's pairs, then a texture of colours a stage */
static struct D3DPixelContainer test_textures[4];
static unsigned test_bits[4][2];
static int test_rows;   /* the pairs are in rows, their coordinates in texels */

/* a texel's number in the swizzled order: the column's and the row's bits
   in turns, the longer side's last bits on top */
static unsigned test_swizzled(unsigned column, unsigned row, unsigned across, unsigned down)
{
	unsigned out = 0, at = 0, bit;
	for (bit = 0; bit < across || bit < down; bit++)
	{
		if (bit < across)
			out |= (column >> bit & 1) << at++;
		if (bit < down)
			out |= (row >> bit & 1) << at++;
	}
	return out;
}

static DWORD test_numbers[4][4];

static void test_set(DWORD numbers[4][4])
{
	int stage;
	for (stage = 0; stage < 4; stage++)
	{
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT00] = numbers[stage][0];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT01] = numbers[stage][1];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT10] = numbers[stage][2];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT11] = numbers[stage][3];
	}
}

static void test_make_numbers(void)
{
	int stage, k;
	for (stage = 0; stage < 4; stage++)
		for (k = 0; k < 4; k++)
		{
			float number = test_next(5) ? 2.0f * test_part() - 1.0f : 0.0f;
			memcpy(&test_numbers[stage][k], &number, sizeof(number));
		}
}

/* the texel of a stage at a place in texels, no filter; 0 when the place is
   too near an edge to say */
static int test_texel(BYTE const *memory, int stage, double u, double v, int is_signed, double out[4])
{
	unsigned wide = 1u << test_bits[stage][0], high = 1u << test_bits[stage][1], column, row, at;
	double x = u - floor(u / wide) * wide, y = v - floor(v / high) * high;
	BYTE const *p = memory + (size_t)stage * 65536u;
	if (fabs(x - floor(x + 0.5)) < TEST_NEAR || fabs(y - floor(y + 0.5)) < TEST_NEAR)
		return 0;
	column = (unsigned)floor(x) & (wide - 1);
	row = (unsigned)floor(y) & (high - 1);
	if (stage == 0)
	{
		double part[2][2];
		int k;
		at = test_rows ? row * ((wide * 2 + 63) & ~63u) / 2 + column : test_swizzled(column, row, test_bits[0][0], test_bits[0][1]);
		for (k = 0; k < 2; k++)
		{
			signed char number = (signed char)p[2 * at + k];
			part[0][k] = p[2 * at + k] / 255.0;
			part[1][k] = number / 127.5;
		}
		/* (alpha, red, green, blue: the sign's bits from the lowest) */
		out[0] = part[is_signed >> 1 & 1][0];
		out[1] = part[is_signed >> 2 & 1][1];
		out[2] = part[is_signed >> 3 & 1][0];
		out[3] = part[is_signed & 1][1];
		return 1;
	}
	at = test_swizzled(column, row, test_bits[stage][0], test_bits[stage][1]);
	out[2] = p[4 * at] / 255.0;
	out[1] = p[4 * at + 1] / 255.0;
	out[0] = p[4 * at + 2] / 255.0;
	out[3] = p[4 * at + 3] / 255.0;
	return 1;
}

static void test_one(struct test_draw *d)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2];
	struct port_target target;
	BYTE *memory = test_memory + (size_t)(d - test_draws) * TEST_ROOM;
	unsigned stage, k, c, feeds[4] = { 0, 0, 0, 0 }, modes = 1, given = 1 + test_next(3);
	double from[4][2], across[4][2], down[4][2];
	unsigned long before = port_pixel_counts.formats_unknown;
	for (k = 0; k < TEST_ROOM; k += 4)
	{
		DWORD word = (test_next(65536) << 16) | test_next(65536);
		memcpy(memory + k, &word, 4);
	}
	port_pixel_kept_moved();
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	/* (the game's: every part but the alpha) */
	d->is_signed = test_next(2) ? 14 : (int)test_next(16);
	test_rows = test_next(4) == 0;
	for (stage = 0; stage < 4; stage++)
	{
		struct D3DPixelContainer *t = &test_textures[stage];
		test_bits[stage][0] = 1 + test_next(6);
		test_bits[stage][1] = 1 + test_next(6);
		memset(t, 0, sizeof(*t));
		t->Data = TEST_PHYSICAL + (DWORD)(memory - test_memory) + stage * 65536u;
		t->Format = (stage ? 0x06u : test_rows ? 0x17u : 0x28u) << 8 | 2u << 4 | 1u << 16;
		if (stage || !test_rows)
			t->Format |= test_bits[stage][0] << 20 | test_bits[stage][1] << 24;
		else
			t->Size = ((1u << test_bits[0][0]) - 1) | ((1u << test_bits[0][1]) - 1) << 12 |
				((((2u << test_bits[0][0]) + 63) / 64) - 1) << 24;
		port_graphics.textures[stage] = (struct D3DBaseTexture *)t;
		D3D__TextureState[stage][D3DTSS_ADDRESSU] = D3D__TextureState[stage][D3DTSS_ADDRESSV] = 1;
		D3D__TextureState[stage][D3DTSS_MAGFILTER] = D3D__TextureState[stage][D3DTSS_MINFILTER] = 1;
		if (stage)
		{
			if (stage == 1 || test_next(3) || stage == given)
				modes |= 6u << (5 * stage);
			feeds[stage] = test_next(stage);
			if (feeds[stage] && !((modes >> (5 * feeds[stage])) & 31))
				feeds[stage] = 0;
		}
		for (c = 0; c < 2; c++)
		{
			/* in texels here, turned into the stage's own below */
			from[stage][c] = 40.0 * test_part() - 20.0;
			across[stage][c] = 0.9 * test_part() - 0.45;
			down[stage][c] = 0.9 * test_part() - 0.45;
		}
	}
	D3D__TextureState[0][D3DTSS_COLORSIGN] = (DWORD)d->is_signed << 28;
	d->fed = feeds[given] != 0;
	test_make_numbers();
	test_set(test_numbers);
	/* the program: one stage's texel as it is */
	memset(&pixel, 0, sizeof(pixel));
	pixel.on = pixel.program = 1;
	pixel.definition.PSTextureModes = modes;
	pixel.definition.PSInputTexture = feeds[2] << 16 | feeds[3] << 20;
	pixel.definition.PSCombinerCount = 1;
	pixel.definition.PSFinalCombinerInputsABCD = PORT_REG_T0 + given;
	pixel.definition.PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + given)) << 8;
	pixel.counts = &port_pixel_counts;
	for (stage = 0; stage < 4; stage++)
	{
		pixel.texture_modes[stage] = (modes >> (5 * stage)) & 31;
		pixel.input_textures[stage] = feeds[stage];
		if (pixel.texture_modes[stage])
			port_sampler_setup(stage, &pixel.samplers[stage], 0);
	}
	/* two triangles over the whole target, every corner at one distance */
	memset(triangles, 0, sizeof(triangles));
	for (k = 0; k < 6; k++)
	{
		static unsigned char const right[6] = { 0, 1, 1, 0, 1, 0 }, low[6] = { 0, 0, 1, 0, 1, 1 };
		struct port_triangle *t = &triangles[k / 3];
		unsigned i = k % 3;
		t->x[i] = right[k] ? TEST_WIDTH : 0.0f;
		t->y[i] = low[k] ? TEST_HEIGHT : 0.0f;
		t->w[i] = 1.0f;
		t->fog[i] = 1.0f;
		for (stage = 0; stage < 4; stage++)
		{
			for (c = 0; c < 2; c++)
				t->texture[i][stage][c] = (float)((from[stage][c] + (right[k] ? across[stage][c] * TEST_WIDTH : 0.0) +
					(low[k] ? down[stage][c] * TEST_HEIGHT : 0.0)) / (stage || !test_rows ? 1u << test_bits[stage][c] : 1u));
			t->texture[i][stage][3] = 1.0f;
		}
	}
	/* what each pixel must be */
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
	{
		double x = k % TEST_WIDTH + 0.5, y = k / TEST_WIDTH + 0.5, texel[4][4];
		int sure[4];
		memset(texel, 0, sizeof(texel));
		for (stage = 0; stage < 4; stage++)
		{
			double place[2];
			sure[stage] = 1;
			if (!((modes >> (5 * stage)) & 31))
				continue;
			for (c = 0; c < 2; c++)
				place[c] = from[stage][c] + across[stage][c] * x + down[stage][c] * y;
			if (stage)
			{
				float m[4];
				double const *fed = texel[feeds[stage]];
				memcpy(m, test_numbers[stage], sizeof(m));
				/* (a part pushes by 255 / 256 of its value: a signed byte over
				   128, port/graphics/water_test.cpp's rule) */
				place[0] += (m[0] * fed[2] + m[2] * fed[1]) * (255.0 / 256.0) * (1u << test_bits[stage][0]);
				place[1] += (m[1] * fed[2] + m[3] * fed[1]) * (255.0 / 256.0) * (1u << test_bits[stage][1]);
			}
			sure[stage] = test_texel(memory, (int)stage, place[0], place[1], d->is_signed, texel[stage]) &&
				(!stage || sure[feeds[stage]]);
		}
		d->known[k] = (BYTE)sure[given];
		d->expected[k] = (DWORD)(texel[given][3] * 255.0 + 0.5) << 24 | (DWORD)(texel[given][0] * 255.0 + 0.5) << 16 |
			(DWORD)(texel[given][1] * 255.0 + 0.5) << 8 | (DWORD)(texel[given][2] * 255.0 + 0.5);
		d->target[k] = ~d->expected[k];
	}
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)d->target;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	if (port_pixel_counts.formats_unknown != before)
		printf("a format is not read\n");
	port_raster(&target, triangles, 2, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	/* and at once the numbers of a draw to come */
	test_make_numbers();
	test_set(test_numbers);
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 300, n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, of_signed = 0, fed = 0, wrong = 0;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
		test_one(&test_draws[slot]);
		if (slot != TEST_WAITING - 1 && n + 1 != draws)
			continue;
		port_raster_finish();
		for (i = 0; i <= slot; i++)
		{
			struct test_draw const *d = &test_draws[i];
			unsigned bad = 0;
			for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
			{
				if (!d->known[k])
				{
					passed++;
					continue;
				}
				pixels++;
				of_signed += (d->is_signed & 12) != 0;
				fed += d->fed;
				bad += d->target[k] != d->expected[k];
			}
			if (bad && told++ < 8)
				fprintf(stderr, "water: draw %u: %u pixels wrong (signed %d, fed %d)\n", n - slot + i, bad, d->is_signed, d->fed);
			wrong += bad;
		}
	}
	printf("water: %u draws, %llu pixels, %llu passed over, %llu of them of signed pairs, %llu fed by a stage of mode 6, %llu wrong\n",
		draws, pixels, passed, of_signed, fed, wrong);
	return wrong != 0;
}
