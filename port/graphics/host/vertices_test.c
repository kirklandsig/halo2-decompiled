/* Compare the named vertex loops with the scalar rules.
   port/graphics/alone_tests.py builds and runs it for 32-bit x86, like
   the game. By hand, from the root on Linux, for this PC's 64 bits:

   clang -O3 -ffp-contract=off -fsigned-char -ffunction-sections -fdata-sections -Wl,--gc-sections \
       -Iport/platform -Wno-ignored-attributes port/graphics/host/vertices_test.c -lm \
       -o build/vertices_test && build/vertices_test

   On ARM64 add -Iport/compat/not_x86 -include port/compat/not_x86/x86_names.h. */
#include "../graphics_streams.c"
#include "../graphics_program_rows.c"
#include "../graphics_triangles_named.c"

#include <fenv.h>

#define TEST_NAME "vertices"
#include "host_test.h"

struct port_graphics_state port_graphics;
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];

enum { ROUNDS = 16384, VERTICES = 80, INDICES = PORT_STREAM_INDICES + 8 };

/* Include both sides of the guard, ties at the raster step and both
   signs of zero. Arbitrary words include NaNs with nonzero payloads. */
static float value(void)
{
	static float const special[] = { 0, -0.0f, INFINITY, -INFINITY, NAN, -NAN, FLT_MIN, -FLT_MAX,
		PORT_GUARD, -PORT_GUARD, PORT_GUARD + 1, PORT_EYE_NEAR, 1, 2, PORT_DEPTH_MAX, 0x1p-149f };
	uint32_t bits = test_next();
	float f;
	if (!(bits & 7))
	{
		bits = test_next();
		memcpy(&f, &bits, sizeof(f));
		return f;
	}
	if (bits & 1)
		return special[(bits >> 8) % (sizeof(special) / sizeof(*special))];
	return ((int)(bits >> 13) - 65536) / 512.0f;
}

/* A separate generation table lets us compare both maps across a
   stamp wrap without clearing either reference array between draws. */
static int names(unsigned round, int plant)
{
	static WORD input[INDICES];
	static UINT order[INDICES], different[INDICES], seen[PORT_STREAM_INDICES], number[PORT_STREAM_INDICES];
	static unsigned generation;
	unsigned const count = round ? 3 * VERTICES + round % 8 : INDICES;
	unsigned used = 0;
	port_stream_order = order;
	port_stream_different = different;
	port_graphics.index_base = test_next() & 65535;
	if (!round)
		port_stream_named_draw = 65534;
	generation++;
	for (unsigned i = 0; i < count; i++)
	{
		WORD const index = round ? (WORD)(test_next() % 192 * 341) : (WORD)i;
		input[i] = index;
		if (seen[index] != generation)
		{
			seen[index] = generation;
			number[index] = used++;
		}
	}
	if (port_stream_name(input, count) != used)
		return 0;
	if (plant)
		order[count - 1] ^= 1;
	for (unsigned i = 0; i < count; i++)
		if (order[i] != number[input[i]] || different[order[i]] != input[i] + port_graphics.index_base)
			return 0;
	return 1;
}

/* Read the result table one lane at a time. Check the untouched
   bytes too, including the back colors and the other program part. */
static int stores(int plant)
{
	port_row rows[PORT_ROWS];
	struct port_vertex_out got[16], expected[16], *out[16];
	enum port_program_part part = test_next() % PORT_PROGRAM_PARTS;
	port_row_shape.part = part;
	port_row_shape.outputs = test_next() & 65535;
	D3D__RenderState[D3DRS_TWOSIDEDLIGHTING] = test_next() & 1;
	memset(got, 0xa5, sizeof(got));
	memcpy(expected, got, sizeof(got));
	for (int r = PORT_ROW_OUTPUT; r < PORT_ROW_INPUT; r++)
		for (int g = 0; g < 4; g++)
			for (int l = 0; l < 4; l++)
				rows[r][g][l] = value();
	for (int i = 0; i < 16; i++)
	{
		int const at = (i * 7) % 16;
		out[i] = got + at;
		for (int k = 0; k < PORT_ROW_RESULTS; k++)
		{
			int const output = port_row_results[k].output;
			if (!port_row_in_part(k, part) || ((output == 7 || output == 8) && !port_two_sided()))
				continue;
			for (int j = 0; j < port_row_results[k].parts; j++)
			{
				float f = port_row_takes(k) ? rows[PORT_ROW_OUTPUT + 4 * output + j][i / 4][i % 4] :
					(float)(j == 3 || port_row_results[k].parts == 1);
				if (port_row_results[k].clamp_color)
					f = f < 0 ? 0 : f > 1 ? 1 : f;
				if (output == PORT_OUTPUT_FOG && !isfinite(f))
					f = f > 0 ? 1 : 0;
				memcpy((char *)&expected[at] + port_row_results[k].place + j * sizeof(f), &f, sizeof(f));
			}
		}
	}
	port_rows_store(rows, part, out, 4);
	if (plant)
		((unsigned char *)&got[0].point_size)[0] ^= 1;
	return !memcmp(got, expected, sizeof(got));
}

static int inspect(unsigned n, int plant)
{
	static struct port_vertex_out vertices[VERTICES], expected[VERTICES];
	struct port_corner_draw draw = { .vertices = vertices, .used = n };
	DWORD const rectangle[] = { 0, 0, 640, 480 };
	struct port_pixel_state pixel = { 0 };
	unsigned char marks[VERTICES];
	float original[VERTICES][2];
	unsigned any = 0;
	__m128 sum = _mm_setzero_ps();
	pixel.depth = test_next() % 3;
	pixel.depth_near = test_next() & 1 ? 1 : PORT_EYE_NEAR;
	for (int j = 0; j < 4; j++)
		pixel.samplers[j].on = test_next() & 1;
	port_stream_parts.used = test_next() & 1;
	port_corner_begin(&draw, &pixel, 1, rectangle);
	draw.z_range = draw.depth == PORT_DEPTH_WINDOW_Z && (test_next() & 1);
	for (unsigned i = 0; i < n; i++)
	{
		struct port_vertex_out *v = vertices + i;
		v->x = original[i][0] = value();
		v->y = original[i][1] = value();
		v->z = value();
		v->w = test_next() & 1 ? value() : 2;
		for (unsigned j = 0; j < 4; j++)
			for (unsigned k = 0; k < 4; k++)
				v->texture[j][k] = (n & 2) ? value() : 1.0f;
	}
	memcpy(expected, vertices, sizeof(vertices));
	for (unsigned i = 0; i < n; i++)
	{
		struct port_vertex_out *v = expected + i;
		int const before = draw.depth == D3DZB_USEW && v->w < draw.near;
		if (fabsf(v->x) <= PORT_GUARD && fabsf(v->y) <= PORT_GUARD && isfinite(v->z) &&
			isfinite(v->w) && v->w >= PORT_EYE_NEAR && !before &&
			(!draw.z_range || (port_depth_bound_distance(v->z, v->w, 1, 0) >= 0 &&
				port_depth_bound_distance(v->z, v->w, 0, PORT_DEPTH_MAX) >= 0)))
		{
			__m128 const on = port_corner_stepped(_mm_loadu_ps(&v->x));
			_mm_storel_pi((__m64 *)(void *)&v->x, on);
			marks[i] = port_corner_sides(&draw, on);
		}
		else
			marks[i] = PORT_CORNER_CUT | (before ? PORT_CORNER_BEFORE : 0);
		any |= marks[i];
		if (!port_vertices_unfinished())
			port_corner_sum(&sum, v, &draw);
	}
	unsigned const got = port_corner_look(&draw);
	if (plant)
		port_corner_marks[0] ^= 1;
	int const nowhere = port_corner_nowhere(&draw);
	draw.sum = sum;
	return !!got == !!any && nowhere == port_corner_nowhere(&draw) && !memcmp(marks, port_corner_marks, n) &&
		!memcmp(vertices, expected, sizeof(vertices)) && !memcmp(port_corner_from, original, n * sizeof(*original));
}

static int facing(unsigned count, int plant)
{
	unsigned order[3 * VERTICES], expected[VERTICES][3], kept = 0, culled = 0;
	DWORD const mode = (DWORD[]){ 0, D3DCULL_CW, D3DCULL_CCW }[test_next() % 3];
	struct port_corner_draw draw = { .order = order, .count = 3 * count, .mode = mode, .culls = mode != 0 };
	for (unsigned i = 0; i < VERTICES; i++)
		for (unsigned j = 0; j < 2; j++)
			port_corner_from[i][j] = test_next() & 1 ? value() : (float)(test_next() % 5);
	for (unsigned i = 0; i < count; i++)
	{
		unsigned *p = order + 3 * i;
		for (int j = 0; j < 3; j++)
			p[j] = test_next() % VERTICES;
		if (i % 7 == 0)
			p[1] = p[2];
		float *a = port_corner_from[p[0]], *b = port_corner_from[p[1]], *c = port_corner_from[p[2]];
		if (draw.culls && port_cull_drops(a[0], a[1], b[0], b[1], c[0], c[1], mode))
			culled++;
		else if (!port_cull_coincident_corners(a[0], a[1], b[0], b[1], c[0], c[1]))
			memcpy(expected[kept++], p, sizeof(*expected));
	}
	port_corner_inside_list(&draw);
	if (plant)
		draw.culled++;
	return draw.kept == kept && draw.left == kept && draw.culled == culled &&
		!memcmp(expected, port_corner_left, kept * sizeof(*expected));
}

int main(void)
{
	if (!port_corner_room_for(VERTICES + 3, 0, VERTICES))
		return 1;
	test_check("detect a wrong number", !names(1, 1));
	test_check("detect a wrong point size", !stores(1));
	test_check("detect a wrong rectangle mark", !inspect(7, 1));
	test_check("detect a wrong cull count", !facing(7, 1));
	for (unsigned i = 0; i < ROUNDS; i++)
	{
		unsigned const n = 65 + i % 16;
		if (i % (ROUNDS / 4) == 0)
		{
			static int const rounding[] = { FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO };
			if (fesetround(rounding[i / (ROUNDS / 4)]))
				return 1;
		}
		int const maps = names(i, 0);
		int outputs = 1;
		for (int k = 0; k < 4; k++)
			outputs &= stores(0);
		int const look = inspect(n, 0), triangles = facing(n, 0);
		if (!maps || !outputs || !look || !triangles)
		{
			printf("round %u, maps %d, stores %d, inspection %d, facing %d\n", i, maps, outputs, look, triangles);
			test_check("reference results", 0);
			return test_done();
		}
	}
	test_check("over a million vertices and triangles agree", 1);
	return test_done();
}
