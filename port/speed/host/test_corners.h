/* port/speed/host/test_corners.h: random corners of a draw as the vertex stage
   gives them, for the host tests of how triangles are put together. */

#ifndef PORT_SPEED_TEST_CORNERS_H
#define PORT_SPEED_TEST_CORNERS_H

#include <math.h>
#include <stdio.h>

#define TEST_PART 24
#include "test_random.h"
#include "test_target.h"

/* the pixel stage's parts: these tests link without it, as they choose the
   near plane */
struct port_pixel_counts port_pixel_counts;
static float test_near;      /* 0: none */

int port_pixel_clip_planes(float *near_plane, float *far_plane)
{
	*near_plane = test_near;
	*far_plane = 16777215.0f;
	return test_near != 0.0f;
}

/* the device's near plane (graphics_target_draw.c) */
static float test_new_near(void)
{
	test_near = test_next(2) ? 0.0f : 0.05f;
	return test_near > 0.0f ? test_near : 1.0f;
}

/* a corner with any numbers but a place on a window SPREAD wide, begun ASIDE
   of its edge, before the NEAR plane */
static void test_corner(struct port_vertex_out *v, float spread, float aside, float near)
{
	float *parts = (float *)v;
	unsigned k;
	for (k = 0; k < sizeof(*v) / sizeof(float); k++)
		parts[k] = test_part() * 100.0f;
	v->x = test_part() * spread - aside;
	v->y = test_part() * spread - aside;
	v->z = test_part() * 16777215.0f;
	v->w = near + test_part() * 1000.0f;
}

/* the triangle of the corners PLACE names */
static void test_triangle(struct port_vertex_out const *v, unsigned const place[3], struct port_triangle *own)
{
	unsigned k;
	for (k = 0; k < 3; k++)
	{
		struct port_vertex_out const *c = &v[place[k]];
		own->x[k] = c->x;
		own->y[k] = c->y;
		own->z[k] = c->z;
		own->w[k] = c->w;
		own->fog[k] = c->fog;
		memcpy(own->color[k], c->color, sizeof(own->color[k]));
		memcpy(own->specular[k], c->specular, sizeof(own->specular[k]));
		memcpy(own->texture[k], c->texture, sizeof(own->texture[k]));
	}
}

#endif
