// Check how a path goes around an obstacle. Rounding a length too soon can change which corner the actor
// chooses.

#include "../../../src/ai/movement/path_obstacles_and_smoothing.cpp"
#include <string.h>
#include "check.h"

/* The inputs at the start of each row of port_paths, in the order of its numbers. */
struct s_port_path_inputs
{
	point2f corners[2], center, previous;
	real waypoint_radius, tangent_scale;
	point2f current, obstacle_center;
	real obstacle_scale;
};

/* How the results name the corner that the actor goes to. */
static real const k_right_corner = 1.0f, k_left_corner = 2.0f;

struct s_port_path_results
{
	point2f waypoint, left_point, right_point;
	real preferred, mirrored;                   /* k_right_corner or k_left_corner */
	point2f right_direction, left_direction;
	real tangent_length;
};

enum { k_path_inputs = 15, k_path_results = 13 };
static_assert(sizeof(s_port_path_inputs) == k_path_inputs * sizeof(real), "path inputs must be consecutive");
static_assert(sizeof(s_port_path_results) == k_path_results * sizeof(real), "path results must be consecutive");

/* Each row holds 15 inputs and 13 console results, as the bits of floats, in the field order of the two structs above.
   The console takes the square root of the sum of the two squares before rounding that sum to float.
   Some lengths use an unrounded y difference in one factor of the square. The corner choice also
   depends on comparing unrounded path lengths. */
static unsigned long const port_paths[][k_path_inputs + k_path_results] =
{
	{ 0xc0af67e9, 0xbe5bb4c1, 0xbf4beeb2, 0x3e1e756e, 0xc0dfe279, 0xbf892c4b, 0xbee45671, 0xc0d036ab,
	  0x40d5170e, 0x3f073d23, 0xbf219e05, 0xbe624785, 0xbed34648, 0xbf9e10e7, 0x3f9cc00d,
	  0xc11a467e, 0x409f81b9, 0xbf4f891a, 0x3e9276b4, 0xc080d375, 0xc00d2c1e, 0x3f800000, 0x3f800000,
	  0xba51a200, 0xbf7ffffb, 0x3ed3676f, 0xbf6928af, 0x3f81c238 },
	{ 0x3e46c4c8, 0x3e3b0538, 0xc02e0b2b, 0x3e619a90, 0x40c67b2c, 0xc0972bb7, 0xbf57a1fe, 0x3f36a001,
	  0x3fe66615, 0x3eadca02, 0x3e7ffb25, 0x3e287b8f, 0xbeda1623, 0xbf02d9bb, 0xc07c6142,
	  0x40c6c241, 0xc081b367, 0xc02df4a7, 0x3e0ab87a, 0x3fa3deb2, 0x3e2ca319, 0x40000000, 0x3f800000,
	  0xbea2823d, 0xbf72c341, 0xbf72cb58, 0xbea251dd, 0x3f5af315 },
	{ 0xc02ecefd, 0x3eacce35, 0x3e5ea630, 0xbf45bcdd, 0xbe0ccc01, 0xbe271454, 0xbf489da3, 0xbe540bee,
	  0x4073d18a, 0x40bfc63f, 0xbfdd6b6a, 0x3ec8651c, 0x3e31f038, 0xbe795d98, 0x3ef4da27,
	  0xc0cccf86, 0x3fae8261, 0x3c7526f0, 0x3f364af1, 0xc061acad, 0x3f22fc63, 0x3f800000, 0x40000000,
	  0x3f6d4643, 0xbec0378e, 0x3f777607, 0xbe83225a, 0x40002cb5 },
	{ 0xbf499f67, 0xbf767c2f, 0xbfb8583a, 0xc027dd77, 0xbfbba9ab, 0xbff0818e, 0x40b290ed, 0x40e43fc8,
	  0xc0f86474, 0x40c0dab9, 0xbf1fc7f4, 0xbe091436, 0xbf02e062, 0x3f670152, 0x3fdcc7f1,
	  0x40805cde, 0x40a46c6f, 0xbe656080, 0xbfdde4a2, 0x3cbe9a80, 0x3f8cc594, 0x3f800000, 0x40000000,
	  0x3ebf193c, 0x3f6d800c, 0xbe28a1b8, 0x3f7c813f, 0x3f807252 },
	{ 0x3e7db71c, 0xbe135d01, 0xbe680c88, 0x3ee5bea1, 0xbf943810, 0x3e46fc8f, 0xc0524eea, 0xbe93c621,
	  0xbf343f89, 0xc0b435eb, 0x4060c5a2, 0x3e0ee5bf, 0x40bb9e28, 0x3e4342b3, 0x3e16fb4f,
	  0xbf389ec3, 0x3f0b40be, 0xbf8d9f68, 0x3fc62006, 0x401179bc, 0xc02b2396, 0x3f800000, 0x40000000,
	  0x3f7ff944, 0xbc6ae57a, 0x3f7f9270, 0x3d6cbf7e, 0x401666b5 }
};

/* How many steps of its last digit each result may be off. The port rounds some of the lengths and differences that
   the console keeps unrounded where the source stores them, and all of them without optimization. U marks the steps
   of the unoptimized port alone. The fifth of the fourth row, 0.023, is the difference of two
   numbers near 1.5: one step of theirs is 64 of its own. */
#define U PORT_UNOPTIMIZED
static int const port_paths_off[][k_path_results] =
{
	{ 0, U(2), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, U(1), U(2), U(2), 1, U(1) },
	{ U(1), U(1), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, 0, 0, 0, 128, 2, 0, 0, U(2), U(1), U(1), 1, U(1) },
	{ 0, 0, 1, 1, 2, 2, 0, 0, 0, 0, 0, 0, 0 }
};

/* point2f_set stores the two tangent directions. For corners on the same side, the angle
   function always returns 0.25 radians. This gives the right corner the smaller total turn.
   The angle function ignores its inputs, so normalize2d can leave them unchanged. */
inline void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}
real normalize2d(point2f *v) { return 1.0f; }
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b) { return 0.25f; }

static s_obstacle_list port_obstacles;

/* Returns the corner to expect for the two mirrored paths, which are equally long. The argument is the console's corner.
   The console and the optimized port keep the right path's differences unrounded, so either path can come out shorter.
   An unoptimized port rounds both alike, so there the right one is never the shorter, and a tie goes to the left. */
static real port_expected_mirrored(real console)
{
#ifdef __OPTIMIZE__
	return console;
#else
	return k_left_corner;
#endif
}

static void port_test(void)
{
	int const rows = NUMBEROF(port_paths);
	int wrong = 0;

	for (int i = 0; i < rows; i++)
	{
		s_port_path_inputs path;
		s_port_path_results result = {}, expected;
		memcpy(&path, port_paths[i], sizeof(path));
		memcpy(&expected, &port_paths[i][k_path_inputs], sizeof(expected));
		point2f const &start = path.corners[0], &end = path.corners[1];

		path_corner_build_waypoint(path.corners, &path.center, &path.previous, path.waypoint_radius, &result.waypoint);

		/* An outside point gives a tangent point. An inside point gives the nearest point on the rim. */
		path_corner_get_tangent_point(&start, &end, path.tangent_scale * 0.25f, false, &result.left_point);
		path_corner_get_tangent_point(&start, &end, 4.0f, true, &result.right_point);

		/* Which corner does the actor go to? First try five arbitrary points.
		   Then use end and its reflection across the x axis as the two corners.
		   The other three points lie on that axis, so the paths have equal lengths before
		   rounding. The console and the optimized port keep the coordinate differences
		   unrounded only for the right path. The unoptimized port rounds them for both paths. */
		result.preferred = path_is_right_corner_preferred(&start, &end, &path.center, &path.previous,
			&path.current) ? k_right_corner : k_left_corner;
		point2f origin = { start.x, 0.0f }, endpoint = { start.y, 0.0f };
		point2f reflected = { end.x, 0.0f - end.y }, current_on_axis = { path.center.x, 0.0f };
		result.mirrored = path_is_right_corner_preferred(&origin, &endpoint, &end, &reflected,
			&current_on_axis) ? k_right_corner : k_left_corner;
		expected.mirrored = port_expected_mirrored(expected.mirrored);

		/* Record both tangent directions and the tangent length for one circular obstacle. */
		port_obstacles.count = 1;
		port_obstacles.obstacles[0].center = path.obstacle_center;
		port_obstacles.obstacles[0].radius = path.obstacle_scale * 0.125f;
		obstacle_tangent_directions(&path.current, &port_obstacles, 0, 0.0625f, &result.right_direction,
			&result.left_direction, &result.tangent_length);
		wrong += !port_same((real const *)&result, (real const *)&expected, port_paths_off[i], k_path_results);
	}
	printf("%d of %d rows of obstacle paths otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a path round an obstacle");
}
