/* port/speed/host/shadow_test.c: the reads of the lights' depth maps in the
   software path (graphics_pixel.c, PORT_W(shadow) and port_sample_shadow),
   a host C test of port/speed/test.py's. It takes graphics_pixel.c in whole
   and links with graphics_raster.c (the things of other files they read are
   here).

   Each draw is a rectangle whose first three stages each read a depth map
   of random depths, of any size from 1 by 1 to 64 by 64, in rows (now and
   then in the swizzled order), through one of the eight compares, with
   random filters and address modes, a border of one colour or of four
   different parts, and coordinates divided by a fourth that changes over
   the rectangle. Two draws of three have only maps the lanes read side by
   side: a draw with one other map goes pixel by pixel. The pixel's colour is
   one stage's answer and its alpha another's. What it must be is worked out
   here from the rule alone, in double: the texels around the place each
   compared with the third coordinate, and the answers weighed. A pixel too
   near a texel's edge, a compare's turn or a rounding step is passed over
   and counted.

   Every fourth draw is a wild one: places without number or without end,
   very far ones, a fourth coordinate that goes through 0, different
   filters near and far, and the first map as the draw's own depth buffer,
   tested and now and then written. The rule says nothing of those; the
   checksum printed takes in every pixel of every draw and each such depth
   buffer, so all the ways of drawing must print the same line.

   Prints "shadow: <draws> draws, <pixels> pixels, <passed> passed over,
   <lit> of them partly lit, <border> past an edge with a border, <wrong>
   wrong, <lookups> reads, checksum <number>". */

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

/* the maps' memory, at this physical address */
#define TEST_PHYSICAL 0x100000u
#define TEST_MAP 65536u
#define TEST_ROOM (3u * TEST_MAP)    /* a draw's three maps */
#define TEST_WAITING 16              /* the draws between two waits */
static BYTE __attribute__((aligned(4096))) test_memory[TEST_WAITING * TEST_ROOM];

void *port_video_pointer(DWORD physical)
{
	return test_memory + (physical - TEST_PHYSICAL);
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
	if (face || level)
		return 0;
	memset(out, 0, sizeof(*out));
	out->width = container->Size ? (container->Size & 0xfff) + 1 : 1u << ((container->Format >> 20) & 15);
	out->height = container->Size ? ((container->Size >> 12) & 0xfff) + 1 : 1u << ((container->Format >> 24) & 15);
	out->depth = 1;
	out->pitch = container->Size ? ((container->Size >> 24) + 1) * 64 : out->width * 4;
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

static double test_part(void)
{
	return (double)test_next(1u << 20) / (double)(1u << 20);
}

#define TEST_WIDTH 96
#define TEST_HEIGHT 64
#define TEST_NEAR 0.004   /* of a texel: as near an edge as the pixel stage's single precision can stand from the double here */

struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	DWORD expected[TEST_WIDTH * TEST_HEIGHT];
	BYTE known[TEST_WIDTH * TEST_HEIGHT];   /* 1: the rule says; 2: and the answer is between 0 and 1; 4: a border was read */
	int wild;
	size_t depth;                /* the bytes of its depth buffer, at the start of its room */
};
static struct test_draw test_draws[TEST_WAITING];

struct test_map
{
	unsigned wide, high, pitch, swizzled, address[2], filter;
	DWORD border, function;
	BYTE const *memory;
};

/* a texel's number in the swizzled order: the column's and the row's bits
   in turns, the longer side's last bits on top */
static unsigned test_swizzled(unsigned column, unsigned row, unsigned wide, unsigned high)
{
	unsigned out = 0, at = 0, bit;
	for (bit = 0; (1u << bit) < wide || (1u << bit) < high; bit++)
	{
		if ((1u << bit) < wide)
			out |= (column >> bit & 1) << at++;
		if ((1u << bit) < high)
			out |= (row >> bit & 1) << at++;
	}
	return out;
}

/* a column or a row through its address mode; -1 for the border */
static int test_place(unsigned mode, int at, int size)
{
	int round = ((at % size) + size) % size, twice = ((at % (2 * size)) + 2 * size) % (2 * size);
	switch (mode)
	{
	case 1: return round;
	case 2: return twice < size ? twice : 2 * size - 1 - twice;
	case 4: return at < 0 || at >= size ? -1 : at;
	default: return at < 0 ? 0 : at >= size ? size - 1 : at;
	}
}

/* the four parts (red first) of a texel's answer; 0 when the depth and the
   compared number are too near each other to say */
static int test_answer(struct test_map const *map, int column, int row, double reference, double out[4], int *border)
{
	int x = test_place(map->address[0], column, (int)map->wide), y = test_place(map->address[1], row, (int)map->high), k;
	DWORD word;
	double depth, answer = 0.0;
	if (x < 0 || y < 0)
	{
		*border = 1;
		for (k = 0; k < 4; k++)
			out[k] = (map->border >> (k == 3 ? 24 : 16 - 8 * k) & 255) / 255.0;
		return 1;
	}
	memcpy(&word, map->memory + (map->swizzled ? 4 * test_swizzled((unsigned)x, (unsigned)y, map->wide, map->high) :
		(unsigned)y * map->pitch + 4 * (unsigned)x), 4);
	depth = word >> 8;
	if (fabs(depth - reference) < 8.0 && map->function != 0x200 && map->function != 0x207)
		return 0;
	if (map->function == 0x207 || (map->function == 0x205) || ((map->function == 0x201 || map->function == 0x203) &&
		depth < reference) || ((map->function == 0x204 || map->function == 0x206) && depth > reference))
		answer = 1.0;
	for (k = 0; k < 4; k++)
		out[k] = answer;
	return 1;
}

static int test_read(struct test_map const *map, double u, double v, double reference, double out[4], int *border)
{
	double x, y, part[4][4];
	int k, c;
	if (map->filter != 2)
	{
		if (fabs(u - floor(u + 0.5)) < TEST_NEAR || fabs(v - floor(v + 0.5)) < TEST_NEAR)
			return 0;
		return test_answer(map, (int)floor(u), (int)floor(v), reference, out, border);
	}
	x = floor(u - 0.5);
	y = floor(v - 0.5);
	for (k = 0; k < 4; k++)
		if (!test_answer(map, (int)x + (k & 1), (int)y + (k >> 1), reference, part[k], border))
			return 0;
	/* (near an edge the two sides' answers meet: nothing to pass over) */
	for (c = 0; c < 4; c++)
	{
		double top = part[0][c] + (part[1][c] - part[0][c]) * (u - 0.5 - x);
		double bottom = part[2][c] + (part[3][c] - part[2][c]) * (u - 0.5 - x);
		out[c] = top + (bottom - top) * (v - 0.5 - y);
	}
	return 1;
}

static void test_one(struct test_draw *d)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2];
	static struct D3DPixelContainer textures[3];
	struct test_map maps[3];
	struct port_target target;
	BYTE *memory = test_memory + (size_t)(d - test_draws) * TEST_ROOM;
	unsigned stage, k, c, modes = 0, colour = test_next(3), alpha = test_next(3), odd = d->wild ? test_next(8) : 0;
	unsigned beside = test_next(3);
	DWORD function = test_next(8) ? 0x201 + test_next(6) : test_next(2) ? 0x200 : 0x207;
	/* a coordinate at the target's first corner, and its change across and down */
	double from[3][4], across[3][4], down[3][4];
	port_pixel_kept_moved();
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	D3D__RenderState[D3DRS_SHADOWFUNC] = function;
	memset(&pixel, 0, sizeof(pixel));
	for (stage = 0; stage < 3; stage++)
	{
		struct test_map *map = &maps[stage];
		struct D3DPixelContainer *t = &textures[stage];
		double steps = test_next(3) ? 0.45 : 1.6;
		map->swizzled = !beside && test_next(4) == 0;
		map->wide = map->swizzled || test_next(2) ? 1u << test_next(7) : 1 + test_next(64);
		map->high = map->swizzled || test_next(2) ? 1u << test_next(7) : 1 + test_next(64);
		if (beside)
		{
			map->wide += map->wide == 1;
			map->high += map->high == 1;
		}
		map->pitch = map->swizzled ? map->wide * 4 : ((map->wide * 4 + 63) & ~63u) + 64 * test_next(3);
		for (c = 0; c < 2; c++)
		{
			unsigned size = c ? map->high : map->wide;
			map->address[c] = 1 + test_next(4);
			if (beside && (map->address[c] == 2 || (map->address[c] == 1 && (size & (size - 1)))))
				map->address[c] = 3 + test_next(2);
		}
		map->filter = test_next(4) ? 2 : 1;
		map->border = test_next(3) == 0 ? 0xffffffffu : test_next(3) == 0 ? 0xff000000u : test_next(4) == 0 ? 0 :
			test_next(2) ? test_next(256) * 0x010101u | test_next(256) << 24 : (test_next(65536) << 16) | test_next(65536);
		map->function = function;
		map->memory = memory + (size_t)stage * TEST_MAP;
		for (k = 0; k < TEST_MAP; k += 4)
		{
			/* sixteen depths, so whole areas are nearer or farther; the
			   byte below, the stencil's, says nothing */
			DWORD word = ((test_next(16) * 0x100000u + 0x80000u) << 8) | test_next(256);
			memcpy(memory + (size_t)stage * TEST_MAP + k, &word, 4);
		}
		memset(t, 0, sizeof(*t));
		t->Data = TEST_PHYSICAL + (DWORD)(map->memory - test_memory);
		t->Format = 0x2eu << 8 | 2u << 4 | 1u << 16;
		if (map->swizzled)
			t->Format |= (DWORD)__builtin_ctz(map->wide) << 20 | (DWORD)__builtin_ctz(map->high) << 24;
		else
			t->Size = (map->wide - 1) | (map->high - 1) << 12 | (map->pitch / 64 - 1) << 24;
		port_graphics.textures[stage] = (struct D3DBaseTexture *)t;
		D3D__TextureState[stage][D3DTSS_ADDRESSU] = map->address[0];
		D3D__TextureState[stage][D3DTSS_ADDRESSV] = map->address[1];
		D3D__TextureState[stage][D3DTSS_BORDERCOLOR] = map->border;
		D3D__TextureState[stage][D3DTSS_MAGFILTER] = map->filter;
		D3D__TextureState[stage][D3DTSS_MINFILTER] = d->wild ? 1 + test_next(2) : map->filter;
		modes |= (test_next(4) ? 2u : 1u) << (5 * stage);
		for (c = 0; c < 2; c++)
		{
			from[stage][c] = test_part() * (c ? map->high : map->wide) - 8.0;
			across[stage][c] = 2.0 * steps * test_part() - steps;
			down[stage][c] = 2.0 * steps * test_part() - steps;
		}
		from[stage][2] = test_part() * 16777215.0;
		across[stage][2] = (test_part() * 16777215.0 - from[stage][2]) / (TEST_WIDTH + TEST_HEIGHT);
		down[stage][2] = across[stage][2] * test_part();
		from[stage][3] = 1.0;
		across[stage][3] = test_next(2) ? 0.0 : test_part() / TEST_WIDTH;
		down[stage][3] = test_next(2) ? 0.0 : test_part() / TEST_HEIGHT;
	}
	if (odd == 1)
		from[0][3] = 0.0, across[0][3] = down[0][3] = 0.0;
	else if (odd == 2)
		from[1][3] = -0.5, across[1][3] = 1.0 / TEST_WIDTH, down[1][3] = 0.0;
	/* the program: a stage's answer for the colour, one's for the alpha */
	pixel.on = pixel.program = 1;
	pixel.definition.PSTextureModes = modes;
	pixel.definition.PSCombinerCount = 1;
	pixel.definition.PSFinalCombinerInputsABCD = PORT_REG_T0 + colour;
	pixel.definition.PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + alpha)) << 8;
	pixel.counts = &port_pixel_counts;
	for (stage = 0; stage < 3; stage++)
	{
		pixel.texture_modes[stage] = (modes >> (5 * stage)) & 31;
		port_sampler_setup(stage, &pixel.samplers[stage], 0);
	}
	/* the first map as the depth buffer (the draw is then waited for as any
	   other, and its map summed) */
	d->depth = 0;
	if (odd >= 6 && !maps[0].swizzled)
	{
		pixel.depth = 2;
		pixel.depth_function = 0x201 + test_next(7);
		pixel.writes_depth = test_next(3) == 0;
		pixel.depth_bits = memory;
		pixel.depth_physical = textures[0].Data;
		pixel.depth_pitch = maps[0].pitch;
		pixel.depth_width = maps[0].wide;
		pixel.depth_height = maps[0].high;
		pixel.depth_near_test = -1.0f;
		pixel.depth_far = 16777215.0f;
		d->depth = (size_t)maps[0].pitch * maps[0].high;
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
		t->z[i] = 8000000.0f + 600000.0f * (float)k;
		for (stage = 0; stage < 3; stage++)
		{
			struct test_map const *map = &maps[stage];
			for (c = 0; c < 4; c++)
				t->texture[i][stage][c] = (float)((from[stage][c] + (right[k] ? across[stage][c] * TEST_WIDTH : 0.0) +
					(low[k] ? down[stage][c] * TEST_HEIGHT : 0.0)) / (map->swizzled && c < 2 ? c ? map->high : map->wide : 1u));
			if (odd == 3 && i == 1)
				t->texture[i][stage][stage & 1] = 1e30f;
			if (odd == 4 && k / 3)
				t->texture[i][stage][stage % 3] = __builtin_nanf("");
			if (odd == 5 && i == 2)
				t->texture[i][stage][stage % 3] = stage & 1 ? -__builtin_inff() : __builtin_inff();
		}
	}
	/* what each pixel must be */
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
	{
		double x = k % TEST_WIDTH + 0.5, y = k / TEST_WIDTH + 0.5, answer[2][4], parts[4];
		int sure = !d->wild, border = 0;
		for (c = 0; c < 2 && sure; c++)
		{
			double at[4];
			unsigned i;
			stage = c ? alpha : colour;
			for (i = 0; i < 4; i++)
				at[i] = from[stage][i] + across[stage][i] * x + down[stage][i] * y;
			sure = test_read(&maps[stage], at[0] / at[3], at[1] / at[3], at[2] / at[3], answer[c], &border);
		}
		d->expected[k] = 0;
		if (sure)
		{
			parts[0] = answer[1][3];
			for (c = 0; c < 3; c++)
				parts[1 + c] = answer[0][c];
			for (c = 0; c < 4; c++)
			{
				double number = parts[c] * 255.0 + 0.5;
				/* too near a step of the target's to say */
				if (fabs(number - floor(number + 0.5)) < 0.02 && parts[c] > 0.0 && parts[c] < 1.0)
					sure = 0;
				d->expected[k] = d->expected[k] << 8 | (DWORD)number;
			}
		}
		d->known[k] = (BYTE)(sure ? 1 | (parts[1] > 0.0 && parts[1] < 1.0) << 1 | border << 2 : 0);
		d->target[k] = ~d->expected[k];
	}
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)d->target;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	port_raster(&target, triangles, 2, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	/* and at once another compare, for a draw to come */
	D3D__RenderState[D3DRS_SHADOWFUNC] = 0x200 + test_next(8);
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 300, n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, partly = 0, border = 0, wrong = 0, sum = 14695981039346656037ull;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
		test_draws[slot].wild = n % 4 == 3;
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
				sum = (sum ^ d->target[k]) * 1099511628211ull;
				if (!d->known[k])
				{
					passed += !d->wild;
					continue;
				}
				pixels++;
				partly += d->known[k] >> 1 & 1;
				border += d->known[k] >> 2 & 1;
				if (d->target[k] != d->expected[k] && !bad++ && told++ < 8)
					fprintf(stderr, "shadow: draw %u: pixel %u, %u is %08lx, not %08lx\n", n - slot + i, k % TEST_WIDTH,
						k / TEST_WIDTH, (unsigned long)d->target[k], (unsigned long)d->expected[k]);
			}
			for (k = 0; k < d->depth; k++)
				sum = (sum ^ test_memory[i * TEST_ROOM + k]) * 1099511628211ull;
			wrong += bad;
		}
	}
	printf("shadow: %u draws, %llu pixels, %llu passed over, %llu of them partly lit, %llu past an edge with a border, "
		"%llu wrong, %lu reads, checksum %llu\n", draws, pixels, passed, partly, border, wrong,
		port_pixel_counts.shadow_lookups, sum);
	return wrong != 0;
}
