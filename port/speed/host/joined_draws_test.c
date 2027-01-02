/* Tests whether joining small draws with the same state in the drawing
   queue preserves the result. A menu letter is one such draw of two triangles.
   This host C test for port/speed/test.py includes graphics_queue.c in full.
   Start at main for the comparison and test_scene for how it repeats a scene.

   Each scene is a row of small draws, most of them the draw before with other
   triangles, over two targets, two textures and one depth buffer. Between two
   draws, now and then, one thing changes: the target, the rectangle, the
   mask, a texture or its filter, the blend, the depth test, the fog or its
   color, the stipple pattern, the alpha test, alpha kill, a constant,
   the processor's rounding. Between draws the test can clear, copy,
   wait for memory, write texels or a target pixel, or wait for everything.
   Some draws are large or read either target, even their own.
   The first run keeps every draw separate.
   The second enables joining small draws and gives each draw a one-in-two
   chance of using vertex indices for its corners. No draws join with the
   queue off or its check on. Both targets, the depth buffer, both textures
   and the copies must match the first run to the last bit.

   Prints "joined_draws: <scenes> scenes, <draws> draws, <joined> of them
   joined, <pixels> pixels changed, <wrong> wrong". */

#include <fenv.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "../../graphics/graphics_queue.c"
#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_SIDE 128
#define TEST_WORDS (TEST_SIDE * TEST_SIDE)
#define TEST_TEXELS 64
#define TEST_DRAWS 400
#define TEST_LARGE 40       /* the triangles of a large draw: more than PORT_RASTER_JOIN_COUNT, so it never joins */
#define TEST_COPIES 8

/* all the memory of a scene: two targets, the depth, two textures, copies */
struct test_memory
{
	DWORD targets[2][TEST_WORDS], depth[TEST_WORDS], texels[2][TEST_TEXELS * TEST_TEXELS], copies[TEST_COPIES][TEST_WORDS];
};
static struct test_memory test_before, test_after[2];
static struct port_pixel_counts test_counts;

static void test_texture(struct port_sampler *s, DWORD *bits, unsigned side)
{
	s->bits = (BYTE *)bits;
	s->width = s->height = side;
	s->depth = 1;
	s->bytes = 4;
	test_levels_in_memory(s, 4);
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

/* the triangles of LIST by their corners' numbers among vertices, which lie in
   another order. The next call overwrites the vertices and corners. */
static struct port_triangle_list test_by_corners(struct port_triangle const *list, unsigned count)
{
	static struct port_vertex_out vertices[3 * TEST_LARGE];
	static unsigned corners[TEST_LARGE][3];
	struct port_triangle_list const out = { NULL, vertices, (unsigned const (*)[3])corners, count, 3 * count };
	unsigned t, i;
	for (t = 0; t < count; t++)
		for (i = 0; i < 3; i++)
		{
			struct port_vertex_out *v = &vertices[corners[t][i] = 3 * (count - 1 - t) + (i + t) % 3];
			v->x = list[t].x[i];
			v->y = list[t].y[i];
			v->z = list[t].z[i];
			v->w = list[t].w[i];
			v->fog = list[t].fog[i];
			memcpy(v->color, list[t].color[i], sizeof(v->color));
			memcpy(v->specular, list[t].specular[i], sizeof(v->specular));
			memcpy(v->texture, list[t].texture[i], sizeof(v->texture));
		}
	return out;
}

/* a program: the first color times stage 0's texel, and a constant; or,
   with fog, the texel weighed against the fog's color. test_weighing_program
   in test_twice.h explains the words of a color program. */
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
	test_blend_by_alpha(p);
	p->texture_modes[0] = PORT_MODE_FLAT;
	test_near_and_far(p);
	p->samplers[0].on = 1;
	p->samplers[0].kind = PORT_TEXEL_ARGB8888;
	p->samplers[0].format = TEST_LINEAR_ARGB8888;
	p->samplers[0].linear = 1;
	p->samplers[0].address_u = p->samplers[0].address_v = D3DTADDRESS_WRAP;
	p->samplers[0].mag_filter = p->samplers[0].min_filter = D3DTEXF_LINEAR;
	p->samplers[0].mip_levels = 1;
}

/* what the draws have in common, which one thing after another changes */
struct test_common
{
	struct port_pixel_state pixel;
	unsigned at, texture, copies;        /* the target and the texture drawn with; the copies made */
	DWORD box[4], mask;
	int rounding;
};
static DWORD test_stipple[32];

/* Each event occupies one of 64 equally likely slots. Clears and texel writes
   each get two slots. From TEST_UNCHANGED on, the draw keeps the previous state. */
enum test_event
{
	TEST_TARGET, TEST_TEXTURE, TEST_BOX, TEST_MASK, TEST_FILTER, TEST_DESTINATION_FACTOR,
	TEST_BLEND, TEST_DEPTH, TEST_FOG, TEST_FOG_COLOR, TEST_STIPPLE, TEST_STIPPLE_ROW,
	TEST_ALPHA_TEST, TEST_CONSTANT, TEST_ROUNDING, TEST_ALPHA_KILL,
	TEST_CLEAR, TEST_CLEAR_AGAIN, TEST_COPY, TEST_WRITE_TEXELS, TEST_WRITE_TEXELS_AGAIN,
	TEST_WAIT_OTHER, TEST_LARGE_DRAW, TEST_FINISH, TEST_WRITE_TARGET,
	TEST_READ_OTHER_TARGET, TEST_READ_OWN_TARGET, TEST_UNCHANGED, TEST_EVENT_SLOTS = 64
};

/* Issue a clear, copy, write or wait between draws. */
static void test_between(struct test_common *c, struct test_memory *m, enum test_event what, DWORD number)
{
	DWORD *words = m->targets[c->at];
	struct port_target target = test_target_of(words, TEST_SIDE, TEST_SIDE);
	enum { width = 20, height = 30 };
	unsigned const x = number & 63, y = number >> 6 & 63;
	unsigned long ticket = 0;
	unsigned k;
	switch (what)
	{
	case TEST_CLEAR:
	case TEST_CLEAR_AGAIN:
		if (!port_raster_clear(&target, x, y, width, height, 0xffffffffu, number))
		{
			port_raster_finish();
			for (k = 0; k < width * height; k++)
				words[(y + k / width) * TEST_SIDE + x + k % width] = number;
		}
		port_memory_epoch++;
		break;
	case TEST_COPY:
		if (c->copies == TEST_COPIES)
			break;
		if (!port_raster_copy(&target, m->copies[c->copies], &ticket))
		{
			port_raster_finish();
			memcpy(m->copies[c->copies], words, sizeof(m->copies[0]));
		}
		else if (number & 1)
			port_raster_copy_wait(ticket);
		c->copies++;
		break;
	case TEST_WRITE_TEXELS:   /* new texels, as the game writes them: it asks for the memory first */
	case TEST_WRITE_TEXELS_AGAIN:
		port_raster_wait_memory(m->texels[c->texture], sizeof(m->texels[0]));
		for (k = 0; k < 200; k++)
			m->texels[c->texture][(number + k * 7) % (TEST_TEXELS * TEST_TEXELS)] = number * (k + 1);
		port_memory_epoch++;
		break;
	case TEST_WAIT_OTHER:   /* a wait for the other texture, which earlier draws may still read */
		port_raster_wait_memory(m->texels[!c->texture], sizeof(m->texels[0]));
		break;
	case TEST_FINISH: port_raster_finish(); break;
	case TEST_WRITE_TARGET:   /* the memory of the target set by hand after a wait for it */
		port_raster_wait_memory(words, sizeof(m->targets[0]));
		words[number % TEST_WORDS] = number;
		port_memory_epoch++;
		break;
	default: break;
	}
}

/* Set the part of the draw's state named by WHAT, using NUMBER where needed. */
static void test_change(struct test_common *c, enum test_event what, DWORD number)
{
	struct port_pixel_state *p = &c->pixel;
	unsigned k;
	switch (what)
	{
	case TEST_TARGET: c->at ^= 1; break;
	case TEST_TEXTURE: c->texture ^= 1; break;
	case TEST_BOX:
		for (k = 0; k < 2; k++)
		{
			c->box[k] = number >> k * 5 & 31;
			c->box[2 + k] = TEST_SIDE - (number >> (10 + k * 5) & 31);
		}
		break;
	case TEST_MASK: c->mask = number & 1 ? 0xffffffffu : 0x00ffffffu; break;
	case TEST_FILTER:
		p->samplers[0].mag_filter = p->samplers[0].min_filter = number & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
		break;
	case TEST_DESTINATION_FACTOR:
		p->destination_factor = number & 1 ? D3DBLEND_INVSRCALPHA : D3DBLEND_ONE;
		break;
	case TEST_BLEND: p->blend = !p->blend; break;
	case TEST_DEPTH:
		p->depth = p->depth ? TEST_DEPTH_OFF : D3DZB_USEW;
		p->depth_function = D3DCMP_LESSEQUAL;
		p->writes_depth = number & 1;
		break;
	case TEST_FOG:
		p->fog = number & 1;
		test_program(p);
		break;
	case TEST_FOG_COLOR: D3D__RenderState[D3DRS_FOGCOLOR] = number; break;
	case TEST_STIPPLE:
		D3D__RenderState[D3DRS_STIPPLEENABLE] = number & 1;
		port_graphics.stipple = test_stipple;
		break;
	case TEST_STIPPLE_ROW: test_stipple[number & 31] = number * 5; break;
	case TEST_ALPHA_TEST:
		p->alpha_test = number & 1;
		p->alpha_function = D3DCMP_GREATER;
		p->alpha_reference = number >> 8 & 127;
		break;
	case TEST_CONSTANT: p->final_constants[0] = number & 0x3f3f3f; break;
	case TEST_ROUNDING: c->rounding = number & 1 ? FE_TOWARDZERO : FE_TONEAREST; break;
	case TEST_ALPHA_KILL: p->kill = number & 1; break;
	default: break;
	}
}

/* Draws the scene from the saved random state. When the first argument is 1,
   the test enables joining where the queue permits it. A random bit selects
   which draws use vertex indices. Both runs consume the same sequence of
   random numbers. */
static void test_scene(int join_and_index, struct test_memory *m, unsigned long long state)
{
	static struct port_triangle list[TEST_LARGE];
	struct test_common c = { .box = { 0, 0, TEST_SIDE, TEST_SIDE }, .mask = 0xffffffffu, .rounding = FE_TONEAREST };
	unsigned n, k, i;
	test_state = state;
	port_raster_finish();
	port_raster_join_value = join_and_index;
	memset(test_stipple, 0x5a, sizeof(test_stipple));
	*m = test_before;
	test_begin(&c.pixel);
	D3D__RenderState[D3DRS_FOGCOLOR] = 0;
	D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
	port_graphics.stipple = NULL;
	for (n = 0; n < TEST_DRAWS; n++)
	{
		unsigned count = 2 * (1 + test_next(3));
		enum test_event what = (enum test_event)test_next(TEST_EVENT_SLOTS);
		float size = 4.0f + 12.0f * test_part();
		DWORD number = test_next(1u << 30);
		struct port_pixel_state drawn;
		struct port_target target;
		if (what == TEST_LARGE_DRAW)
			count = TEST_LARGE;
		else if (what < TEST_CLEAR)
			test_change(&c, what, number);
		else if (what < TEST_READ_OTHER_TARGET)
			test_between(&c, m, what, number);
		for (k = 0; k < count; k += 2)
			test_square(list + k, size, 1000.0f + (float)(number >> 8 & 0xffff));
		drawn = c.pixel;
		if (what == TEST_READ_OTHER_TARGET)
			test_texture(&drawn.samplers[0], m->targets[!c.at], TEST_SIDE);
		else if (what == TEST_READ_OWN_TARGET)
			test_texture(&drawn.samplers[0], m->targets[c.at], TEST_SIDE);
		else
			test_texture(&drawn.samplers[0], m->texels[c.texture], TEST_TEXELS);
		/* test_square gives the coordinates as fractions of the texture. A texture in rows is read by texels, so
		   they are multiplied by its side. */
		for (k = 0; k < count; k++)
			for (i = 0; i < 3; i++)
			{
				list[k].texture[i][0][0] *= (float)drawn.samplers[0].width;
				list[k].texture[i][0][1] *= (float)drawn.samplers[0].width;
			}
		test_depth_in(&drawn, m->depth, TEST_SIDE, TEST_SIDE);
		target = test_target_of(m->targets[c.at], TEST_SIDE, TEST_SIDE);
		/* A fresh target description can leave different padding before the pixel pointer on every draw. */
		memset((BYTE *)&target + sizeof(target.physical), n, offsetof(struct port_target, bits) - sizeof(target.physical));
		fesetround(c.rounding);
		if (join_and_index && number >> 4 & 1)
		{
			struct port_triangle_list const by_corners = test_by_corners(list, count);
			port_raster_list(&target, &by_corners, c.box[0], c.box[1], c.box[2], c.box[3], c.mask, &drawn);
		}
		else
			port_raster(&target, list, count, c.box[0], c.box[1], c.box[2], c.box[3], c.mask, &drawn);
		fesetround(FE_TONEAREST);
		/* The device moves the epoch on by one after each draw. Any further step tells the queue that the memory
		   may have changed, and then the next draw does not join. */
		port_memory_epoch++;
	}
	port_raster_finish();
}

int main(int argc, char **argv)
{
	unsigned scenes = test_count_of(argc, argv, 100), s, k, target;
	unsigned long long wrong = 0, state, changed = 0;
	for (s = 0; s < scenes; s++)
	{
		BYTE *bytes = (BYTE *)&test_before;
		for (k = 0; k < sizeof(test_before) / sizeof(DWORD); k++)
		{
			DWORD word = (k + s) * 2654435761u;
			memcpy(bytes + k * sizeof(word), &word, sizeof(word));
		}
		for (k = 0; k < TEST_WORDS; k++)
			test_before.depth[k] = 0xffffff00u;
		state = test_state;
		test_scene(0, &test_after[0], state);
		test_scene(1, &test_after[1], state);
		for (target = 0; target < 2; target++)
			for (k = 0; k < TEST_WORDS; k++)
				changed += test_after[0].targets[target][k] != test_before.targets[target][k];
		if (memcmp(&test_after[0], &test_after[1], sizeof(test_after[0])) != 0 && wrong++ < 5)
			fprintf(stderr, "joined_draws: scene %u differs with the small draws joined and half of all by their corners\n", s);
	}
	printf("joined_draws: %u scenes, %u draws, %lu of them joined, %llu pixels changed, %llu wrong\n", scenes, scenes * TEST_DRAWS,
		port_raster_joined, changed, wrong);
	return wrong != 0;
}
