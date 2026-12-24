/* port/speed/host/joined_test.c: small draws of one state joined in the
   drawing queue (graphics_raster.c: a letter of the menus' text
   is a draw of two triangles), a host C test of port/speed/test.py's. It
   takes graphics_raster.c in whole and links with graphics_pixel.c (the
   things of other files they read are here).

   Each scene is a row of small draws, most of them the draw before with
   other triangles, over two targets, two textures and one depth buffer.
   Between two draws, now and then, one thing changes, each thing a draw is
   made of in its turn: the target, the rectangle, the mask, a texture or
   its filter, the blend, the depth test, the fog's colour, the stipple
   pattern, the numbers of texture mode 6, a constant, the processor's
   rounding; or something comes between: a clear, a copy, a wait for the
   texture's memory and new texels in it, a wait for other memory, a large
   draw, a draw that reads the other target, a wait for everything. A scene
   is drawn with every draw apart and with small draws joined: both targets,
   the depth and the copies must be the same to the last bit.

   Prints "joined: <scenes> scenes, <draws> draws, <joined> of them joined,
   <pixels> pixels drawn, <wrong> wrong". */

#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../graphics/graphics_raster.c"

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

#define TEST_SIDE 128
#define TEST_WORDS (TEST_SIDE * TEST_SIDE)
#define TEST_TEXELS 64
#define TEST_DRAWS 400
#define TEST_LARGE 40
#define TEST_COPIES 8
#define TEST_KIND 1                  /* a word a texel, alpha on top (graphics_pixel.c) */

/* all the memory of a scene: two targets, the depth, two textures, copies */
struct test_memory
{
	DWORD targets[2][TEST_WORDS], depth[TEST_WORDS], texels[2][TEST_TEXELS * TEST_TEXELS], copies[TEST_COPIES][TEST_WORDS];
};
static struct test_memory test_before, test_after[2];
static struct port_pixel_counts test_counts;

static void test_target(struct port_target *target, DWORD *bits)
{
	memset(target, 0, sizeof(*target));
	target->bits = (BYTE *)bits;
	target->width = TEST_SIDE;
	target->height = TEST_SIDE;
	target->pitch = TEST_SIDE * 4;
	target->format = 0x12;
}

static void test_texture(struct port_sampler *s, DWORD *bits, unsigned side)
{
	s->bits = (BYTE *)bits;
	s->mips[0].offset = 0;
	s->mips[0].width = s->mips[0].height = side;
	s->mips[0].pitch = s->pitch = side * 4;
	s->mips[0].size = s->mips[0].slice = s->size = s->slice = side * side * 4;
	s->mips[0].depth = s->depth = s->levels = 1;
	s->width = s->height = side;
	s->bytes = 4;
}

/* a letter's square of SIZE at a random place, or a leaning one */
static void test_square(struct port_triangle *t, float size, float far)
{
	float x = (TEST_SIDE + 8) * test_part() - 8, y = (TEST_SIDE + 8) * test_part() - 8, u = test_part(), v = test_part();
	float lean = test_next(4) ? 0 : size * (test_part() - 0.5f), color[4];
	unsigned k, i, part;
	for (part = 0; part < 4; part++)
		color[part] = test_part();
	for (k = 0; k < 2; k++)
		for (i = 0; i < 3; i++)
		{
			unsigned corner = k ? (i == 0 ? 0 : i + 1) : i, right = corner == 1 || corner == 2, low = corner >= 2;
			unsigned stage;
			t[k].x[i] = x + (right ? size : 0) + (low ? lean : 0);
			t[k].y[i] = y + (low ? size : 0);
			t[k].w[i] = 1.0f;
			t[k].z[i] = far;
			t[k].fog[i] = 0.5f;
			for (part = 0; part < 4; part++)
				t[k].color[i][part] = color[part];
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				t[k].texture[i][stage][0] = u + (right ? 0.2f : 0);
				t[k].texture[i][stage][1] = v + (low ? 0.2f : 0);
				t[k].texture[i][stage][2] = 0;
				t[k].texture[i][stage][3] = 1.0f;
			}
		}
}

/* a program: the first colour times stage 0's texel, and a constant; or,
   with fog, the texel weighed against the fog's colour */
static void test_program(struct port_pixel_state *p)
{
	p->on = p->program = 1;
	p->definition.PSCombinerCount = 1;
	p->definition.PSFinalCombinerInputsABCD = p->fog ? 0x13080300 : 0x08040001;
	p->definition.PSFinalCombinerInputsEFG = 0x00001800;
}

static void test_begin(struct port_pixel_state *p)
{
	memset(p, 0, sizeof(*p));
	test_program(p);
	p->counts = &test_counts;
	p->blend = 1;
	p->source_factor = 0x302;
	p->destination_factor = 0x303;
	p->operation = 0x8006;
	p->texture_modes[0] = 1;
	p->depth_near = 10.0f;
	p->depth_near_test = 10.0f - 10.0f / 1024.0f;
	p->depth_far = 16777215.0f;
	p->samplers[0].on = 1;
	p->samplers[0].kind = TEST_KIND;
	p->samplers[0].format = 0x12;
	p->samplers[0].linear = 1;
	p->samplers[0].address_u = p->samplers[0].address_v = 1;
	p->samplers[0].mag_filter = p->samplers[0].min_filter = 2;
	p->samplers[0].mip_levels = 1;
}

/* the scene: every random number is drawn whatever way the draws go */
static void test_scene(int joins, struct test_memory *m, unsigned long long state)
{
	static struct port_triangle list[TEST_LARGE];
	static DWORD stipple[32];
	struct port_pixel_state pixel;
	struct port_target target;
	unsigned long ticket = 0;
	unsigned at = 0, texture = 0, copies = 0, n, k;
	DWORD box[4] = { 0, 0, TEST_SIDE, TEST_SIDE }, mask = 0xffffffffu;
	int rounding = FE_TONEAREST;
	test_state = state;
	port_raster_finish();
	port_raster_join_value = joins;
	memset(stipple, 0x5a, sizeof(stipple));
	*m = test_before;
	test_begin(&pixel);
	D3D__RenderState[D3DRS_FOGCOLOR] = 0;
	D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
	port_graphics.stipple = NULL;
	for (n = 0; n < TEST_DRAWS; n++)
	{
		unsigned count = 2 * (1 + test_next(3)), change = test_next(64);
		struct port_pixel_state drawn;
		float size = 4.0f + 12.0f * test_part();
		DWORD number = test_next(1u << 30);
		switch (change)
		{
		case 0: at ^= 1; break;
		case 1: texture ^= 1; break;
		case 2: for (k = 0; k < 2; k++) { box[k] = number >> k * 5 & 31; box[2 + k] = TEST_SIDE - (number >> (10 + k * 5) & 31); } break;
		case 3: mask = number & 1 ? 0xffffffffu : 0x00ffffffu; break;
		case 4: pixel.samplers[0].mag_filter = pixel.samplers[0].min_filter = 1 + (number & 1); break;
		case 5: pixel.destination_factor = number & 1 ? 0x303 : 1; break;
		case 6: pixel.blend = !pixel.blend; break;
		case 7: pixel.depth = pixel.depth ? 0 : 2; pixel.depth_function = 0x203; pixel.writes_depth = number & 1; break;
		case 8: pixel.fog = number & 1; test_program(&pixel); break;
		case 9: D3D__RenderState[D3DRS_FOGCOLOR] = number; break;
		case 10: D3D__RenderState[D3DRS_STIPPLEENABLE] = number & 1; port_graphics.stipple = stipple; break;
		case 11: stipple[number & 31] = number * 5; break;
		case 12: pixel.alpha_test = number & 1; pixel.alpha_function = 0x204; pixel.alpha_reference = number >> 8 & 127; break;
		case 13: pixel.final_constants[0] = number & 0x3f3f3f; break;
		case 14: rounding = number & 1 ? FE_TOWARDZERO : FE_TONEAREST; break;
		case 15: pixel.kill = number & 1; break;
		case 16:   /* a clear of a part */
		case 17:
			test_target(&target, m->targets[at]);
			if (!port_raster_clear(&target, number & 63, number >> 6 & 63, 20, 30, 0xffffffffu, number))
			{
				port_raster_finish();
				for (k = 0; k < 600; k++)
					m->targets[at][((number >> 6 & 63) + k / 20) * TEST_SIDE + (number & 63) + k % 20] = number;
			}
			port_memory_epoch++;
			break;
		case 18:   /* a copy out */
			test_target(&target, m->targets[at]);
			if (copies == TEST_COPIES)
				break;
			if (!port_raster_copy(&target, m->copies[copies], &ticket))
			{
				port_raster_finish();
				memcpy(m->copies[copies], m->targets[at], sizeof(m->copies[0]));
			}
			else if (number & 1)
				port_raster_copy_wait(ticket);
			copies++;
			break;
		case 19:   /* new texels, as the game writes them: it asks for the memory first */
		case 20:
			port_raster_wait_memory(m->texels[texture], sizeof(m->texels[0]));
			for (k = 0; k < 200; k++)
				m->texels[texture][(number + k * 7) % (TEST_TEXELS * TEST_TEXELS)] = number * (k + 1);
			port_memory_epoch++;
			break;
		case 21:   /* a wait for other memory, which nothing draws with */
			port_raster_wait_memory(m->texels[!texture], sizeof(m->texels[0]));
			break;
		case 22: count = TEST_LARGE; break;
		case 23: port_raster_finish(); break;
		case 24:   /* the memory of the target set by hand after a wait for it */
			port_raster_wait_memory(m->targets[at], sizeof(m->targets[0]));
			m->targets[at][number % TEST_WORDS] = number;
			port_memory_epoch++;
			break;
		default: break;
		}
		for (k = 0; k < count; k += 2)
			test_square(list + k, size, 1000.0f + (float)(number >> 8 & 0xffff));
		drawn = pixel;
		if (change == 25)   /* a draw that reads the other target */
			test_texture(&drawn.samplers[0], m->targets[!at], TEST_SIDE);
		else if (change == 26)   /* or the one it draws on */
			test_texture(&drawn.samplers[0], m->targets[at], TEST_SIDE);
		else
			test_texture(&drawn.samplers[0], m->texels[texture], TEST_TEXELS);
		for (k = 0; k < count; k++)
			for (unsigned i = 0; i < 3; i++)
			{
				list[k].texture[i][0][0] *= (float)drawn.samplers[0].width;
				list[k].texture[i][0][1] *= (float)drawn.samplers[0].width;
			}
		drawn.depth_bits = (BYTE *)m->depth;
		drawn.depth_pitch = TEST_SIDE * 4;
		drawn.depth_width = drawn.depth_height = TEST_SIDE;
		test_target(&target, m->targets[at]);
		fesetround(rounding);
		port_raster(&target, list, count, box[0], box[1], box[2], box[3], mask, &drawn);
		fesetround(FE_TONEAREST);
		port_memory_epoch++;
	}
	port_raster_finish();
}

int main(int argc, char **argv)
{
	unsigned scenes = argc > 1 ? (unsigned)atoi(argv[1]) : 100, s, k;
	unsigned long long wrong = 0, state, changed = 0;
	for (s = 0; s < scenes; s++)
	{
		DWORD *words = (DWORD *)&test_before;
		for (k = 0; k < sizeof(test_before) / 4; k++)
			words[k] = (k + s) * 2654435761u;
		for (k = 0; k < TEST_WORDS; k++)
			test_before.depth[k] = 0xffffff00u;
		state = test_state;
		test_scene(0, &test_after[0], state);
		test_scene(1, &test_after[1], state);
		for (k = 0; k < 2 * TEST_WORDS; k++)
			changed += test_after[0].targets[0][k] != test_before.targets[0][k];
		if (memcmp(&test_after[0], &test_after[1], sizeof(test_after[0])) != 0 && wrong++ < 5)
			fprintf(stderr, "joined: scene %u differs with the small draws joined\n", s);
	}
	printf("joined: %u scenes, %u draws, %lu of them joined, %llu pixels changed, %llu wrong\n", scenes, scenes * TEST_DRAWS,
		port_raster_joined, changed, wrong);
	return wrong != 0;
}
