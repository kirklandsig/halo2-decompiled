// Check how a path goes around an obstacle. Rounding a length too soon can change which corner the actor
// chooses.

#include "../../../src/path_obstacles_and_smoothing.cpp"
#include <string.h>
#include "check.h"

/* Each row holds 16 inputs followed by 13 console results. The console takes the square root of the
   sum of the two squares before rounding that sum to float. Some lengths use an unrounded y difference
   in one factor of the square. The corner choice also depends on comparing unrounded path lengths.
   The port rounds these lengths and differences where the source stores them, so some results are off by the
   steps in port_paths_off. */
static unsigned long const port_paths[][29] =
{
	{ 0xc0af67e9, 0xbe5bb4c1, 0xbf4beeb2, 0x3e1e756e, 0xc0dfe279, 0xbf892c4b, 0xbee45671, 0xc0d036ab,
	  0x40d5170e, 0x3f073d23, 0xbf219e05, 0xbe624785, 0xbed34648, 0xbf9e10e7, 0x3f9cc00d, 0x3ee39b9c,
	  0xc11a467e, 0x409f81b9, 0xbf4f891a, 0x3e9276b4, 0xc080d375, 0xc00d2c1e, 0x3f800000, 0x3f800000,
	  0xba51a200, 0xbf7ffffb, 0x3ed3676f, 0xbf6928af, 0x3f81c238 },
	{ 0x3e46c4c8, 0x3e3b0538, 0xc02e0b2b, 0x3e619a90, 0x40c67b2c, 0xc0972bb7, 0xbf57a1fe, 0x3f36a001,
	  0x3fe66615, 0x3eadca02, 0x3e7ffb25, 0x3e287b8f, 0xbeda1623, 0xbf02d9bb, 0xc07c6142, 0xbf56f0da,
	  0x40c6c241, 0xc081b367, 0xc02df4a7, 0x3e0ab87a, 0x3fa3deb2, 0x3e2ca319, 0x40000000, 0x3f800000,
	  0xbea2823d, 0xbf72c341, 0xbf72cb58, 0xbea251dd, 0x3f5af315 },
	{ 0xc02ecefd, 0x3eacce35, 0x3e5ea630, 0xbf45bcdd, 0xbe0ccc01, 0xbe271454, 0xbf489da3, 0xbe540bee,
	  0x4073d18a, 0x40bfc63f, 0xbfdd6b6a, 0x3ec8651c, 0x3e31f038, 0xbe795d98, 0x3ef4da27, 0x3fe90c07,
	  0xc0cccf86, 0x3fae8261, 0x3c7526f0, 0x3f364af1, 0xc061acad, 0x3f22fc63, 0x3f800000, 0x40000000,
	  0x3f6d4643, 0xbec0378e, 0x3f777607, 0xbe83225a, 0x40002cb5 },
	{ 0xbf499f67, 0xbf767c2f, 0xbfb8583a, 0xc027dd77, 0xbfbba9ab, 0xbff0818e, 0x40b290ed, 0x40e43fc8,
	  0xc0f86474, 0x40c0dab9, 0xbf1fc7f4, 0xbe091436, 0xbf02e062, 0x3f670152, 0x3fdcc7f1, 0x3fa99e61,
	  0x40805cde, 0x40a46c6f, 0xbe656080, 0xbfdde4a2, 0x3cbe9a80, 0x3f8cc594, 0x3f800000, 0x40000000,
	  0x3ebf193c, 0x3f6d800c, 0xbe28a1b8, 0x3f7c813f, 0x3f807252 },
	{ 0x3e7db71c, 0xbe135d01, 0xbe680c88, 0x3ee5bea1, 0xbf943810, 0x3e46fc8f, 0xc0524eea, 0xbe93c621,
	  0xbf343f89, 0xc0b435eb, 0x4060c5a2, 0x3e0ee5bf, 0x40bb9e28, 0x3e4342b3, 0x3e16fb4f, 0xbfff211a,
	  0xbf389ec3, 0x3f0b40be, 0xbf8d9f68, 0x3fc62006, 0x401179bc, 0xc02b2396, 0x3f800000, 0x40000000,
	  0x3f7ff944, 0xbc6ae57a, 0x3f7f9270, 0x3d6cbf7e, 0x401666b5 }
};

/* How many steps of its last digit each result may be off. The fifth of the fourth row, 0.023, is the difference of two
   numbers near 1.5: one step of theirs is 64 of its own. */
#define U PORT_UNOPTIMIZED
/* A corner is 1 or 2, which are so many steps apart. The two ways of the mirrored case are equally long, so the rounding
   decides, and without optimization it decides otherwise in two rows. */
#define EITHER_CORNER U(1 << 23)
static int const port_paths_off[][13] =
{
	{ 0, U(2), 0, 0, 0, 0, 0, EITHER_CORNER, 0, 0, 0, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, EITHER_CORNER, U(1), U(2), U(2), 1, U(1) },
	{ U(1), U(1), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, 0, 0, 0, 128, 2, 0, 0, U(2), U(1), U(1), 1, U(1) },
	{ 0, 0, 1, 1, 2, 2, 0, 0, 0, 0, 0, 0, 0 }
};

/* point2f_set supplies the tangent directions. The fixed angles decide between corners on the same side. */
inline void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}
real normalize2d(point2f *v) { return 1.0f; }
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b) { return 0.25f; }

static s_obstacle_list port_obstacles;

static void port_test(void)
{
	int wrong = 0, rows = sizeof(port_paths) / sizeof(port_paths[0]);

	for (int i = 0; i < rows; i++)
	{
		real in[16], out[13];

		memcpy(in, port_paths[i], sizeof(in));
		memset(out, 0, sizeof(out));

		/* Build a waypoint from two corner points, the centre, the previous point and the radius. */
		path_corner_build_waypoint((point2f const *)&in[0], (point2f const *)&in[4],
			(point2f const *)&in[6], in[8], (point2f *)&out[0]);

		/* An outside point gives a tangent point. An inside point gives the nearest point on the rim. */
		path_corner_get_tangent_point((point2f const *)&in[0], (point2f const *)&in[2],
			in[9] * 0.25f, false, (point2f *)&out[2]);
		path_corner_get_tangent_point((point2f const *)&in[0], (point2f const *)&in[2],
			4.0f, true, (point2f *)&out[4]);

		/* Record 1 for right and 2 for left. Try five arbitrary points, then mirror the corners
		   across the x axis. Only the right path keeps its coordinate differences unrounded. */
		out[6] = path_is_right_corner_preferred((point2f const *)&in[0], (point2f const *)&in[2],
			(point2f const *)&in[4], (point2f const *)&in[6], (point2f const *)&in[10]) ? 1.0f : 2.0f;
		point2f origin = { in[0], 0.0f }, endpoint = { in[1], 0.0f }, first = { in[2], in[3] };
		point2f second = { in[2], 0.0f - in[3] }, target = { in[4], 0.0f };
		out[7] = path_is_right_corner_preferred(&origin, &endpoint, &first, &second, &target) ? 1.0f : 2.0f;

		/* Record both tangent directions and the tangent length for one circular obstacle. */
		port_obstacles.count = 1;
		port_obstacles.obstacles[0].center.x = in[12];
		port_obstacles.obstacles[0].center.y = in[13];
		port_obstacles.obstacles[0].radius = in[14] * 0.125f;
		obstacle_tangent_directions((point2f const *)&in[10], &port_obstacles, 0, 0.0625f, (point2f *)&out[8],
			(point2f *)&out[10], &out[12]);
		wrong += !port_same(out, (real const *)&port_paths[i][16], port_paths_off[i], 13);
	}
	printf("%d of %d rows of obstacle paths otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a path round an obstacle");
}
