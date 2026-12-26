/* The points, vectors, colors, rotations and transforms that the whole game uses, and small functions on them
   that are expanded in place. */

#ifndef REAL_MATH_TYPES_H
#define REAL_MATH_TYPES_H

#include <math.h>

/* the largest real */
#define k_real_max 3.4028234663852886e+38f

union point3f
{
	real n[3];
	struct { real x, y, z; };
};

union vector3f
{
	real n[3];
	struct { real i, j, k; };

	/* For unit vectors: true if both pack to the same 17-bit direction index, or if the squared distance
	   between the two unpacked directions is below 0.05 (direction_quantized_comparison.cpp). */
	bool quantized_equal(vector3f const *other) const;
};

struct color3f { real red, green, blue; };
struct color4f
{
	real alpha;
	union
	{
		struct { real red, green, blue; };
		color3f rgb;
	};
};
struct hsv3f { real hue, saturation, value; };

struct point2f { real x, y; };
struct real_bounds { real lo, hi; };
struct box2f { real x0, x1, y0, y1; };

union quaternionf
{
	real n[4];
	struct { real i, j, k, w; };
	struct { vector3f vector; real scalar; };
};

struct matrix3x3
{
	vector3f forward;
	vector3f left;
	vector3f up;
};

/* A scale, three axes and a position, 13 reals in all. */
struct transform4x3f
{
	real scale;
	union
	{
		matrix3x3 rotation;
		struct
		{
			vector3f forward;
			vector3f left;
			vector3f up;
		};
	};
	point3f position;
};

/* The points whose dot product with n is d. */
struct plane3f
{
	union
	{
		vector3f n;
		struct { real i, j, k; };
	};
	real d;
};

/* Converts a real to an integer, dropping the fraction. The assembly block matches the original's code. */
#if GAME_BUILD
#include "float_rounding.h"
/* The instruction reads a float from memory. On ARM the port also supplies
   its result for a NaN or a number outside the range of a signed long. */
__forceinline long real_truncate(real x)
{
#ifdef PORT_TRUNCATE
	return PORT_TRUNCATE(PORT_ROUNDED(x));
#else
	return (long)PORT_ROUNDED(x);
#endif
}
#else
__forceinline long real_truncate(real x)
{
	__asm
	{
		movss xmm0, x
		cvttss2si eax, xmm0
	}
}
#endif

/* Scales a vector to unit length and returns its old length. A vector shorter than 0.0001 stays as it is and
   gives 0. This inline form of vector3f_normalize_get_length in render_light_setup.cpp adds the squares
   in a different order to match the original's code. */
static inline real normalize_inline(vector3f *v)
{
	real m = (real)sqrt(v->j * v->j + (v->i * v->i + v->k * v->k));
	if (!(fabs(m) < 0.0001f))
	{
		real inv = 1.f / m;
		v->i = inv * v->i;
		v->j = inv * v->j;
		v->k = v->k * inv;
		return m;
	}
	return 0.f;
}

/* The shared constants. Pointers such as g_real_math_origin3d, g_real_math_forward3d and
   g_real_math_identity_quaternion point at or into the last four: six zeros for every origin, zero vector and
   zero angle; the identity orientation; the identity matrix, whose rows are the x, y and z axes; and a matrix
   whose rows are the negative axes. */
struct real_quaternion_transform;
extern color4f const g_color_opaque_white, g_color_opaque_gray, g_color_opaque_black, g_color_opaque_red, g_color_opaque_green, g_color_opaque_blue, g_color_opaque_yellow, g_color_opaque_pink, g_color_opaque_orange;
extern real const g_real_math_zero_components[6];
extern real_quaternion_transform const g_real_math_identity_orientation;
extern transform4x3f const g_matrix4x3_identity_transform;
extern transform4x3f const g_matrix4x3_negative_identity;

/* For each axis and side (axis * 2 + 1 for the positive side): the two coordinates that a projection along
   the axis keeps, in order, and then the axis (polygon_clip_and_projection.cpp). */
extern short const g_projection_axis_order_table[6][3];
/* This table in vocalization_selection.cpp reverses the coordinate order changes above. */
extern short const g_projection_inverse_axis_table[6][3];

static inline real dot3f(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

static inline real length_sq3f(vector3f const *v)
{
	return v->i * v->i + v->j * v->j + v->k * v->k;
}

static inline void vector3d_from_points3d(point3f const *p0, point3f const *p1, vector3f *out)
{
	out->i = p1->x - p0->x;
	out->j = p1->y - p0->y;
	out->k = p1->z - p0->z;
}

static inline void vector2d_from_points2d(point2f const *p0, point2f const *p1, point2f *out)
{
	out->x = p1->x - p0->x;
	out->y = p1->y - p0->y;
}

__inline point3f *real_point3d_set(point3f *point, real x, real y, real z)
{
	point->x = x;
	point->y = y;
	point->z = z;
	return point;
}

/* A vector as three dwords. copy_vector copies it in this form to match the original's code. */
struct s_dwords3 { dword a, b, c; };

inline void copy_vector(vector3f *dest, vector3f const *src)
{
	s_dwords3 *d = (s_dwords3 *)dest;
	s_dwords3 const *s = (s_dwords3 const *)src;
	d->a = s->a;
	d->b = s->b;
	d->c = s->c;
}

static inline void vector3f_assign(vector3f *vector, real i, real j, real k)
{
	vector->i = i;
	vector->j = j;
	vector->k = k;
}

static inline real plane_distance_to_point(plane3f const *plane, point3f const *point)
{
	return plane->i * point->x + plane->j * point->y + plane->k * point->z - plane->d;
}

/* Scales a quaternion to unit length, or makes it the identity rotation if its length is 0. */
static __forceinline void quaternion_unit_or_identity(quaternionf *q)
{
	real length_squared = q->i * q->i + q->j * q->j + q->k * q->k + q->w * q->w;

	if (length_squared > 0.0f)
	{
		double scale = 1.0f / sqrt(length_squared);

		q->i = (real)(q->i * scale);
		q->j = (real)(q->j * scale);
		q->k = (real)(q->k * scale);
		q->w = (real)(q->w * scale);
	}
	else
	{
		q->i = 0.0f;
		q->j = 0.0f;
		q->k = 0.0f;
		q->w = 1.0f;
	}
}

/* Steps a random seed and returns 16 random bits. */
static inline dword random_next(dword *seed)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return *seed >> 16;
}

/* Steps the seed and returns a random integer from 0 to range - 1. */
static inline short random_index(dword *seed, short range)
{
	return (short)((random_next(seed) * range) >> 16);
}

/* The same step as random_next. file and line have no effect. */
static inline dword _random(dword *seed, char const *file, long line)
{
	*seed = 1664525 * *seed + 1013904223;
	return *seed >> 16;
}

/* Steps the seed and returns a random real from 0 to 1, both included. */
static inline real random_next_real(dword *seed, char const *file, long line)
{
	return (real)_random(seed, file, line) * (1.f / 65535.f);
}

/* True if a real is neither infinite nor NaN: its exponent bits are not all set. */
static inline bool real_value_is_finite(real value)
{
	return (*(long *)&value & 0x7f800000) != 0x7f800000;
}

/* random_real_between.cpp */
real distance3d(point3f const *a, point3f const *b);
real random_real_between(dword *seed, char const *file, long line, real lower_bound, real upper_bound);

#endif
