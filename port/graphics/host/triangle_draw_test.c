/* Check depth bias (port_target_bias) and line widths (port_line_triangles) on the corners
   shared by software and Vulkan before either draws a pixel.
   Run with port/graphics/alone_tests.py. */
#include "../graphics_target_draw.c"
#include "../graphics_triangles.c"

#define TEST_NAME "triangles"
#include "host_test.h"

static void test_depth_bias(void)
{
	struct port_pixel_state pixel = { .depth = PORT_DEPTH_WINDOW_Z };
	struct port_triangle z = { .x = { 0, 8, 0 }, .y = { 0, 0, 8 }, .z = { 1000, 1032, 904 } };
	/* Four steps to the right, twelve nearer going down. Each unit takes 1 + 12/4 steps. */
	port_target_bias(&z, 1, &pixel, 8);
	test_check("bias 8 moves z by eight depth steps and twice the larger slope",
		z.z[0] == 968 && z.z[1] == 1000 && z.z[2] == 872);

	pixel.depth = D3DZB_USEW;
	struct port_triangle flat = { .x = { 0, 8, 0 }, .y = { 0, 0, 8 }, .w = { 8388608, 8388608, 8388608 } };
	port_target_bias(&flat, 1, &pixel, 1);
	test_check("one depth step on a distant flat surface", flat.w[0] == 8388607);

	/* Across 128 pixels 1/w doubles. The slope of w is 1024 at the far end and 256 at the near end. */
	struct port_triangle wall = { .x = { 0, 128, 0 }, .y = { 0, 0, 8 }, .w = { 131072, 65536, 131072 } };
	port_target_bias(&wall, 1, &pixel, 1);
	test_check("bias 1 takes one step plus a quarter of the slope of w at each corner",
		wall.w[0] == 131072 - 257 && wall.w[1] == 65536 - 65 && wall.w[2] == wall.w[0]);

	/* Halve the span and use the game's larger bias. Only the near corner would cross the near plane. */
	struct port_triangle steep = { .x = { 0, 64, 0 }, .y = { 0, 0, 8 }, .w = { 131072, 65536, 131072 } };
	pixel.depth_near = 65000;
	port_target_bias(&steep, 1, &pixel, 8);
	test_check("a steep surface takes the full bias where it stays beyond the near plane",
		steep.w[0] == 131072 - 4104 && steep.w[1] == 65536 && steep.w[2] == steep.w[0]);
}

/* Return the width of the triangles port_line_triangles makes for requested, or 0 if it makes none.
   For a horizontal line the two sides are exactly the line width apart. */
static float line_width(float requested)
{
	struct port_vertex_out a = { 0 }, b = { .x = 16 };
	struct port_triangle triangles[2];
	if (!port_line_triangles(triangles, &a, &b, requested, 0))
		return 0;
	return triangles[0].y[2] - triangles[0].y[0];
}

static void test_line_width(void)
{
	int wrong = 0;
	for (int i = 0; i < 511; i++)
	{
		float const midpoint = (i + 0.5f) / 8;
		wrong += line_width(midpoint - 1.0f / 256) != i / 8.0f;
		wrong += line_width(midpoint) != (i + 1) / 8.0f;
	}
	test_check("line widths round up at every midpoint between eighths and down just below it", !wrong);
	test_check("a line stops at 511 eighths even for a width too large for an integer",
		line_width(63.875f) == 63.875f && line_width(64) == 63.875f && line_width(1.0e30f) == 63.875f);
	test_check("a line of width zero makes no triangles, a negative width or NaN one pixel",
		line_width(0.0f) == 0 && line_width(-0.0f) == 0 && line_width(-1.0f) == 1 && line_width(NAN) == 1);
}

/* Both ends round down to sixteenths. For a run of 4 and a rise of 2,
   width 2 puts each side one pixel up or down and half a pixel across. */
static void test_corners(void)
{
	struct port_vertex_out a = { .x = 0.01f, .y = 0.01f }, b = { .x = 4, .y = 2 };
	struct port_triangle t[2];
	float const step = 1.0f / PORT_RASTER_STEP;
	test_check("a sloping line has two parallel sides and square ends",
		port_line_triangles(t, &a, &b, 2, 0) == 2 &&
		t[0].x[0] == 0.5f + step && t[0].y[0] == -1 &&
		t[0].x[1] == 4.5f + step && t[0].y[1] == 1 &&
		t[1].x[1] == 3.5f + step && t[1].y[1] == 3 &&
		t[1].x[2] == -0.5f + step && t[1].y[2] == 1);
	b.point_size = 3;
	test_check("a sprite includes the far edges and supplies a fourth texture component of one",
		port_point_triangles(t, &b, 1) == 2 && t[0].x[2] == 5.5f + step &&
		t[0].y[2] == 3.5f + step && t[0].texture[2][3][3] == 1);
	a = (struct port_vertex_out){ .x = 4, .w = -2 };
	b = (struct port_vertex_out){ .x = 8, .w = 6, .fog = 1, .color[3] = 1, .specular[0] = 1, .texture[3][2] = 1 };
	test_check("halfway to the head of a trail the new end has half the alpha, specular, texture and fog",
		port_line_triangles(t, &a, &b, 2, 2) == 2 && t[0].x[0] == 10 + step && t[0].w[0] == 2 &&
		t[0].color[0][3] == 0.5f && t[0].specular[0][0] == 0.5f && t[1].texture[2][3][2] == 0.5f &&
		t[1].fog[2] == 0.5f && t[0].color[1][3] == 1);
	test_check("a trail short of the near plane has no pixels", !port_line_triangles(t, &a, &b, 2, 8));
}

int main(void)
{
	test_depth_bias();
	test_line_width();
	test_corners();
	return test_done();
}
