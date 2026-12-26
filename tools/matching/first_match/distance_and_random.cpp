/* Two functions that a header of the game holds inline and that some of its callers call all the same: distance3d
   (0x3ea30) and random_real_between (0x259d0).

       python tools/matching/match.py "/O2 /Gr" tools/matching/first_match/distance_and_random.cpp \
           tools/matching/first_match/distance_and_random_callers.cpp -- \
           "?distance3d@@YIMPBTpoint3f@@0@Z=3ea30" "?random_real_between@@YIMPAKPBDJMM@Z=259d0"

   __declspec(noinline) keeps them out of line here and does not change what they compile to. How they are written
   decides the match: distance3d adds the squares of k, j and i in this order, and random_real_between takes the random
   value into a local first. The compiler leaves out the arguments file and line, which nothing uses, as it did in the
   original. */

#include <math.h>

typedef float real;

union point3f
{
	real n[3];
	struct { real x, y, z; };
};

union vector3f
{
	real n[3];
	struct { real i, j, k; };
};

__inline real square_root(
	real x)
{
	return (real)sqrt(x);
}

__inline vector3f *vector3d_from_points3d(
	point3f const *a,
	point3f const *b,
	vector3f *result)
{
	result->i = b->x - a->x;
	result->j = b->y - a->y;
	result->k = b->z - a->z;
	return result;
}

__declspec(noinline) real distance3d(
	point3f const *a,
	point3f const *b)
{
	vector3f v;
	vector3d_from_points3d(a, b, &v);
	return square_root(v.k*v.k + v.j*v.j + v.i*v.i);
}

__inline unsigned long random_next(
	unsigned long *seed,
	char const *file,
	long line)
{
	*seed = 1664525 * *seed + 1013904223;
	return *seed >> 16;
}

__inline real random_next_real(
	unsigned long *seed,
	char const *file,
	long line)
{
	return (real)random_next(seed, file, line) * (1.f / 65535.f);
}

__declspec(noinline) real random_real_between(
	unsigned long *seed,
	char const *file,
	long line,
	real lower_bound,
	real upper_bound)
{
	real random = random_next_real(seed, file, line);
	return lower_bound + (upper_bound - lower_bound) * random;
}
