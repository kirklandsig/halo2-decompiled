/* port/speed/host/spread_test.c: a texture read several times along a
   pixel's longer side (the anisotropic filter) and the alpha state of a
   stage of mode 6, in the software path (graphics_pixel.c, "the
   anisotropic filter"), a host C test of port/speed/test.py's.
   It takes graphics_pixel.c in whole and links with graphics_raster.c (the
   things of other files they read are here).

   Each draw covers the target with two triangles or a mesh of small ones,
   on a plane seen at a slant or straight on. Its pixels give one stage's
   texel, or two stages' product, the textures random colours with all
   their levels; a stage asks for up to four reads, for two, or for none. A
   pixel's colour is worked out here from the rule alone, in double, with
   this file's own reading of a texel, and may be a step of 255 away. A
   pixel whose number of reads stands within a hair of the next one's is
   passed over and counted. Every seventh draw is of the other kind: a
   stage of mode 6 that is not moved, whose texels' alpha is 0 or not, with
   the stage's alpha state on or off: a pixel of alpha 0 must be left as it
   was.

   Prints "spread: <draws> draws, <pixels> pixels, <passed> passed over,
   <several> of several reads, <killed> left out, <wrong> wrong, sum <a
   checksum of every pixel>". */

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

/* the textures' memory, at this physical address: each a chain of levels */
#define TEST_PHYSICAL 0x100000u
#define TEST_ROOM 0x20000u
#define TEST_WAITING 8               /* the draws between two waits */
static BYTE __attribute__((aligned(4096))) test_memory[TEST_WAITING * 2 * TEST_ROOM];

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
	DWORD across = (container->Format >> 20) & 15, down = (container->Format >> 24) & 15, i;
	DWORD offset = 0, width = 0, height = 0;
	if (face || level >= ((container->Format >> 16) & 15))
		return 0;
	for (i = 0; i <= level; i++)
	{
		offset += width * height * 4;
		width = i < across ? 1u << (across - i) : 1;
		height = i < down ? 1u << (down - i) : 1;
	}
	memset(out, 0, sizeof(*out));
	out->width = width;
	out->height = height;
	out->depth = 1;
	out->pitch = width * 4;
	out->offset = offset;
	out->slice = out->size = width * height * 4;
	return 1;
}

int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	(void)surface;
	(void)out;
	return 0;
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
#define TEST_NEAR 0.002
#define TEST_BEFORE 0x40302010u      /* what a pixel holds before its draw */

/* a draw's one plane of 1/w, and its stages' */
struct test_stage
{
	BYTE const *memory;
	unsigned across, down, most;       /* the size's bits; the most reads */
	double place[2][3];                /* over w, in texels: at the corner, a step across, a step down */
	double bias;
};
struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	int kill, stages;
	double q[3];
	struct test_stage stage[2];
};
static struct test_draw test_draws[TEST_WAITING];
static struct D3DPixelContainer test_textures[TEST_WAITING][2];

/* a texel's number in the swizzled order */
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

static void test_texel(struct test_stage const *s, unsigned level, double column, double row, double weight, double out[4])
{
	unsigned across = s->across > level ? s->across - level : 0, down = s->down > level ? s->down - level : 0, i;
	size_t offset = 0;
	BYTE const *p;
	for (i = 0; i < level; i++)
		offset += (size_t)4 << ((s->across > i ? s->across - i : 0) + (s->down > i ? s->down - i : 0));
	p = s->memory + offset + 4 * test_swizzled((unsigned)(long)column & ((1u << across) - 1),
		(unsigned)(long)row & ((1u << down) - 1), across, down);
	out[0] += weight * p[2];
	out[1] += weight * p[1];
	out[2] += weight * p[0];
	out[3] += weight * p[3];
}

/* one read at a place in level 0's texels: four texels of a level, or of two */
static void test_read(struct test_stage const *s, double u, double v, double level, double weight, double out[4])
{
	unsigned low = (unsigned)level, last = s->across > s->down ? s->across : s->down, step;
	double part = level - low;
	for (step = 0; step < 2; step++)
	{
		unsigned at = low + step > last ? last : low + step;
		double x = u / (double)(1u << s->across) * (double)(1u << (s->across > at ? s->across - at : 0)) - 0.5;
		double y = v / (double)(1u << s->down) * (double)(1u << (s->down > at ? s->down - at : 0)) - 0.5;
		double a = x - floor(x), b = y - floor(y), w = weight * (step ? part : 1.0 - part);
		test_texel(s, at, floor(x), floor(y), w * (1.0 - a) * (1.0 - b), out);
		test_texel(s, at, floor(x) + 1.0, floor(y), w * a * (1.0 - b), out);
		test_texel(s, at, floor(x), floor(y) + 1.0, w * (1.0 - a) * b, out);
		test_texel(s, at, floor(x) + 1.0, floor(y) + 1.0, w * a * b, out);
	}
}

/* a stage's colour at a pixel, 0 to 255 a part; the number of its reads,
   or 0 when it is too near the next one's to say */
static unsigned test_colour(struct test_draw const *d, struct test_stage const *s, double x, double y, double out[4])
{
	double q = d->q[0] + d->q[1] * x + d->q[2] * y, at[2], across[2], down[2], longer, shorter, level;
	double const *along;
	unsigned reads = 1, last = s->across > s->down ? s->across : s->down, i;
	int c;
	for (c = 0; c < 2; c++)
	{
		at[c] = (s->place[c][0] + s->place[c][1] * x + s->place[c][2] * y) / q;
		across[c] = (s->place[c][1] - at[c] * d->q[1]) / q;
		down[c] = (s->place[c][2] - at[c] * d->q[2]) / q;
	}
	longer = hypot(across[0], across[1]);
	shorter = hypot(down[0], down[1]);
	along = longer > shorter ? across : down;
	if (fabs(longer / shorter - 1.0) < TEST_NEAR)
		return 0;
	if (longer < shorter)
	{
		double other = longer;
		longer = shorter;
		shorter = other;
	}
	if (s->most > 1)
	{
		double ratio = longer / shorter;
		if (fabs(longer - 1.0) < TEST_NEAR || (ratio < s->most && fabs(ratio - floor(ratio + 0.5)) < TEST_NEAR))
			return 0;
		if (longer > 1.0)
			reads = ratio > s->most ? s->most : (unsigned)ceil(ratio);
		level = log2(ratio > s->most ? longer / s->most : shorter);
	}
	else
		level = log2(longer);
	/* (a hair's place decides the filter there, not the level: level 0 both) */
	level += s->bias;
	level = level < 0.0 ? 0.0 : level > last ? last : level;
	for (c = 0; c < 4; c++)
		out[c] = 0.0;
	for (i = 1; i <= reads; i++)
	{
		double part = (double)i / (reads + 1) - 0.5;
		test_read(s, at[0] + part * along[0], at[1] + part * along[1], level, 1.0 / reads, out);
	}
	return reads;
}

/* the kill draws' texel: the nearest, no levels; 0 near an edge */
static int test_nearest(struct test_draw const *d, struct test_stage const *s, double x, double y, double out[4])
{
	double q = d->q[0] + d->q[1] * x + d->q[2] * y, at[2];
	int c;
	for (c = 0; c < 2; c++)
	{
		at[c] = (s->place[c][0] + s->place[c][1] * x + s->place[c][2] * y) / q;
		if (fabs(at[c] - floor(at[c] + 0.5)) < TEST_NEAR)
			return 0;
	}
	for (c = 0; c < 4; c++)
		out[c] = 0.0;
	test_texel(s, 0, floor(at[0]), floor(at[1]), 1.0, out);
	return 1;
}

static void test_corner(struct test_draw const *d, struct port_triangle *t, unsigned i, double x, double y, unsigned const at[2])
{
	double q = d->q[0] + d->q[1] * x + d->q[2] * y;
	int k, c;
	t->x[i] = (float)x;
	t->y[i] = (float)y;
	t->w[i] = (float)(1.0 / q);
	t->fog[i] = 1.0f;
	for (k = 0; k < 4; k++)
		t->texture[i][k][3] = 1.0f;
	for (k = 0; k < d->stages; k++)
		for (c = 0; c < 2; c++)
			t->texture[i][at[k]][c] = (float)((d->stage[k].place[c][0] + d->stage[k].place[c][1] * x + d->stage[k].place[c][2] * y) / q /
				(double)(1u << (c ? d->stage[k].down : d->stage[k].across)));
}

static void test_one(struct test_draw *d, unsigned slot, unsigned number)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2 * 24 * 16];
	struct port_target target;
	unsigned at[2], k, x, y, step = test_next(2) ? 0 : 4 + 4 * test_next(3), count = 0;
	int slanted = test_next(4) != 0;
	D3DPIXELSHADERDEF *program = &port_graphics.pixel_shader_program;
	memset(d, 0, sizeof(*d));
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	memset(program, 0, sizeof(*program));
	memset(port_graphics.textures, 0, sizeof(port_graphics.textures));
	d->kill = number % 7 == 6;
	d->stages = d->kill ? 1 : 1 + (int)test_next(2);
	at[0] = d->kill ? 1 + test_next(3) : test_next(4);
	at[1] = (at[0] + 1 + test_next(3)) & 3;
	d->q[0] = 1.0;
	d->q[1] = slanted ? (test_part() - 0.5) * 1.6 / TEST_WIDTH : 0.0;
	d->q[2] = slanted ? (test_part() - 0.5) * 1.6 / TEST_HEIGHT : 0.0;
	if (d->q[1] < 0.0)
		d->q[0] -= d->q[1] * TEST_WIDTH;
	if (d->q[2] < 0.0)
		d->q[0] -= d->q[2] * TEST_HEIGHT;
	for (k = 0; k < (unsigned)d->stages; k++)
	{
		struct test_stage *s = &d->stage[k];
		struct D3DPixelContainer *t = &test_textures[slot][k];
		DWORD *state = D3D__TextureState[at[k]];
		BYTE *memory = test_memory + (slot * 2 + k) * TEST_ROOM;
		double turn = 6.2831853 * test_part(), first = pow(2.0, 5.0 * test_part() - 1.0), second = first * pow(2.0, 6.0 * test_part() - 3.0);
		unsigned i, levels;
		float bias;
		for (i = 0; i < TEST_ROOM; i += 4)
		{
			DWORD word = (test_next(65536) << 16) | test_next(65536);
			if (d->kill && test_next(2))
				word &= 0xffffffu;
			memcpy(memory + i, &word, 4);
		}
		s->memory = memory;
		s->across = 1 + test_next(7);
		s->down = 1 + test_next(7);
		s->most = test_next(4) == 0 ? 1 : test_next(4) == 0 ? 2 : 4;
		s->bias = test_next(3) ? 0.0 : ((int)test_next(9) - 4) / 4.0;
		if (d->kill)
			first = 0.9 * test_part(), second = 0.9 * test_part();
		s->place[0][1] = first * cos(turn);
		s->place[1][1] = first * sin(turn);
		turn += 6.2831853 * test_part();
		s->place[0][2] = second * cos(turn);
		s->place[1][2] = second * sin(turn);
		s->place[0][0] = 100.0 * test_part() - 50.0;
		s->place[1][0] = 100.0 * test_part() - 50.0;
		/* a stage at the other's own places: its texture's size alone may differ */
		if (k && test_next(2))
		{
			memcpy(s->place, d->stage[0].place, sizeof(s->place));
			s->across = d->stage[0].across;
			s->down = d->stage[0].down;
			if (test_next(2))
				s->bias = d->stage[0].bias;
		}
		levels = (s->across > s->down ? s->across : s->down) + 1;
		memset(t, 0, sizeof(*t));
		t->Data = TEST_PHYSICAL + (DWORD)(memory - test_memory);
		t->Format = 0x06u << 8 | 2u << 4 | (d->kill ? 1 : levels) << 16 | s->across << 20 | s->down << 24;
		port_graphics.textures[at[k]] = (struct D3DBaseTexture *)t;
		state[D3DTSS_ADDRESSU] = state[D3DTSS_ADDRESSV] = 1;
		state[D3DTSS_MAGFILTER] = state[D3DTSS_MINFILTER] = d->kill ? 1 : s->most > 1 ? 3 : 2;
		state[D3DTSS_MIPFILTER] = d->kill ? 0 : 2;
		state[D3DTSS_MAXANISOTROPY] = s->most;
		bias = (float)s->bias;
		if (!d->kill)
			memcpy(&state[D3DTSS_MIPMAPLODBIAS], &bias, sizeof(bias));
		program->PSTextureModes |= (d->kill ? 6u : 1u) << (5 * at[k]);
		if (d->kill)
		{
			d->kill = 1 + (test_next(4) != 0);
			state[D3DTSS_ALPHAKILL] = d->kill == 2 ? 4 : 0;
		}
	}
	port_pixel_kept_moved();
	/* the program: a stage's texel, or the product of two */
	program->PSCombinerCount = 1;
	if (d->stages == 2)
		program->PSFinalCombinerInputsABCD = (DWORD)(PORT_REG_T0 + at[0]) << 24 | (DWORD)(PORT_REG_T0 + at[1]) << 16;
	else
		program->PSFinalCombinerInputsABCD = PORT_REG_T0 + at[0];
	program->PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + at[0])) << 8;
	port_graphics.has_pixel_shader_program = 1;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x01010101;
	port_pixel_begin(&pixel);
	memset(triangles, 0, sizeof(triangles));
	for (y = 0; y < TEST_HEIGHT; y += step ? step : TEST_HEIGHT)
		for (x = 0; x < TEST_WIDTH; x += step ? step : TEST_WIDTH)
		{
			unsigned right = step ? x + step : TEST_WIDTH, bottom = step ? y + step : TEST_HEIGHT;
			right = right > TEST_WIDTH ? TEST_WIDTH : right;
			bottom = bottom > TEST_HEIGHT ? TEST_HEIGHT : bottom;
			test_corner(d, &triangles[count], 0, x, y, at);
			test_corner(d, &triangles[count], 1, right, y, at);
			test_corner(d, &triangles[count++], 2, right, bottom, at);
			test_corner(d, &triangles[count], 0, x, y, at);
			test_corner(d, &triangles[count], 1, right, bottom, at);
			test_corner(d, &triangles[count++], 2, x, bottom, at);
		}
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
		d->target[k] = TEST_BEFORE;
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)d->target;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	port_raster(&target, triangles, count, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 210, n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, several = 0, killed = 0, wrong = 0, sum = 14695981039346656037ull;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
		test_one(&test_draws[slot], slot, n);
		if (slot != TEST_WAITING - 1 && n + 1 != draws)
			continue;
		port_raster_finish();
		for (i = 0; i <= slot; i++)
		{
			struct test_draw const *d = &test_draws[i];
			unsigned bad = 0, first = 0;
			for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
			{
				double x = k % TEST_WIDTH + 0.5, y = k / TEST_WIDTH + 0.5, colour[2][4], part;
				unsigned reads = 0, more = 0;
				DWORD word = d->target[k];
				int c, off = 0;
				sum = (sum ^ word) * 1099511628211ull;
				if (d->kill)
				{
					if (!test_nearest(d, &d->stage[0], x, y, colour[0]))
					{
						passed++;
						continue;
					}
					if (d->kill == 2 && colour[0][3] == 0.0)
					{
						killed++;
						pixels++;
						bad += word != TEST_BEFORE;
						continue;
					}
				}
				else if (!(reads = test_colour(d, &d->stage[0], x, y, colour[0])) ||
					(d->stages == 2 && !(more = test_colour(d, &d->stage[1], x, y, colour[1]))))
				{
					passed++;
					continue;
				}
				pixels++;
				several += reads > 1 || more > 1;
				for (c = 0; c < 4; c++)
				{
					part = colour[0][c];
					if (d->stages == 2 && c < 3)
						part *= colour[1][c] / 255.0;
					off |= fabs(part - (double)(word >> (c == 3 ? 24 : 16 - 8 * c) & 255)) > 1.0;
				}
				if (off && !bad)
					first = k;
				bad += (unsigned)off;
			}
			if (bad && told++ < 8)
				fprintf(stderr, "spread: draw %u: %u pixels wrong, the first at %u %u (%d stages, most %u %u, kill %d)\n", n - slot + i,
					bad, first % TEST_WIDTH, first / TEST_WIDTH, d->stages, d->stage[0].most, d->stage[1].most, d->kill);
			wrong += bad;
		}
	}
	printf("spread: %u draws, %llu pixels, %llu passed over, %llu of several reads, %llu left out, %llu wrong, sum %016llx\n",
		draws, pixels, passed, several, killed, wrong, sum);
	return wrong != 0;
}
