/* Defines the points, directions, colors and transforms shared by the game and renderer.
   Start with point2f and point3f for the types. The inline math starts at real_truncate.
   The random draws start at random_next. real_value_is_finite checks incoming values. */

#ifndef REAL_MATH_TYPES_H
#define REAL_MATH_TYPES_H

#include "base_definitions.h"
#include <math.h>

enum
{
	k_real_axis_count = 3,
	k_real_quaternion_component_count = k_real_axis_count + 1,
	k_real_projection_count = 2 * k_real_axis_count
};

/* Largest finite real. */
#define k_real_max 3.4028234663852886e+38f
#define k_real_math_minimum_length 0.0001f
#define k_real_math_exponent_mask 0x7f800000

/* A position or offset in a plane, including screen coordinates. */
struct point2f
{
	real x;
	real y;
};

/* Position in three dimensions. Array indices run from x through z. */
union point3f
{
	real n[k_real_axis_count];
	struct
	{
		real x;
		real y;
		real z;
	};
};

/* Direction or displacement, in the same axis order as point3f. */
union vector3f
{
	real n[k_real_axis_count];
	struct
	{
		real i;
		real j;
		real k;
	};
	point2f xy; /* The horizontal part as a point. */
	point3f xyz; /* All three components as a point. */

	/* Two unit vectors compare equal if both pack to the same 17-bit direction index, or if the squared distance
	   between the two unpacked directions is below 0.05 (direction_quantized_comparison.cpp). */
	bool quantized_equal(vector3f const *other) const;
};

/* Red, green and blue intensities without opacity. */
struct color3f
{
	real red;
	real green;
	real blue;
};

/* Colors for blending put opacity before the three color components. */
struct color4f
{
	real alpha;
	union
	{
		struct
		{
			real red;
			real green;
			real blue;
		};
		color3f rgb;
	};
};

/* Color interpolation measures hue in turns. Zero saturation gives gray. */
struct hsv3f
{
	real hue;
	real saturation;
	real value;
};

/* A position or offset in pixels. */
struct short_point2d
{
	short x;
	short y;
};

/* Edges in pixels, measured from the upper left. */
struct short_rectangle2d
{
	short top;
	short left;
	short bottom;
	short right;
};

/* Lower and upper ends of a range. */
struct real_bounds
{
	real lo;
	real hi;
};

/* An axis-aligned rectangle with the two bounds of each axis together.
   The interface uses the same coordinate order for projected rectangles in s_float_rect. */
struct box2f
{
	real x0;
	real x1;
	real y0;
	real y1;
};

/* A rotation stores its vector part first and its scalar part in w. */
union quaternionf
{
	real n[k_real_quaternion_component_count];
	struct
	{
		real i;
		real j;
		real k;
		real w;
	};
	struct
	{
		vector3f vector;
		real scalar;
	};
};

/* The local x, y and z axes in the space they map into. */
struct matrix3x3
{
	vector3f forward;
	vector3f left;
	vector3f up;
};

/* Maps a local point into the other frame by applying a uniform scale, rotating it
   onto the three axes and adding the position. A displacement skips the last step. */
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

/* A point lies on the plane if its dot product with n equals d. */
struct plane3f
{
	union
	{
		vector3f n;
		struct
		{
			real i;
			real j;
			real k;
		};
	};
	real d;
};

/* A vector as three dwords. copy_vector copies it in this form to match the original's code. */
struct s_dwords3
{
	dword a;
	dword b;
	dword c;
};

struct real_quaternion_transform;

extern color4f const g_color_opaque_white;
extern color4f const g_color_opaque_gray;
extern color4f const g_color_opaque_black;
extern color4f const g_color_opaque_red;
extern color4f const g_color_opaque_green;
extern color4f const g_color_opaque_blue;
extern color4f const g_color_opaque_yellow;
extern color4f const g_color_opaque_pink;
extern color4f const g_color_opaque_orange;

/* Origins, zero vectors and zero angles share these six components. The identity quaternion
   starts the identity orientation. The two matrices supply the positive and negative axes. */
extern real const g_real_math_zero_components[2 * k_real_axis_count];
extern real_quaternion_transform const g_real_math_identity_orientation;
extern transform4x3f const g_matrix4x3_identity_transform;
extern transform4x3f const g_matrix4x3_negative_identity;

/* Selects the coordinates that stay when projection leaves out one axis of a point.
   Each row gives the two coordinates kept, in order, then the axis dropped.
   For each axis, row 2 * axis is for a plane whose normal points along the negative axis.
   The next row is for a normal along the positive axis. The order differs so that the corners
   of a polygon keep their direction around the normal. */
extern short const g_projection_axis_order_table[k_real_projection_count][k_real_axis_count];

/* Reverses the order given by the same row of g_projection_axis_order_table.
   The three entries give the positions of x, y and z in the reordered point. */
extern short const g_projection_inverse_axis_table[k_real_projection_count][k_real_axis_count];

/* Converts a real to an integer, dropping the fraction. The assembly block matches the original's code. */
#if GAME_BUILD
#include "float_rounding.h"
/* Converts a real to a signed long by dropping the fraction. The console instruction
   reads a float from memory. On ARM the port also supplies the instruction's result
   for a NaN or a number outside the range of a signed long. */
__forceinline long real_truncate(real number)
{
#ifdef PORT_TRUNCATE
	return PORT_TRUNCATE(PORT_ROUNDED(number));
#else
	return (long)PORT_ROUNDED(number);
#endif
}
#else
__forceinline long real_truncate(real number)
{
	__asm
	{
		movss xmm0, number
		cvttss2si eax, xmm0
	}
}
#endif

/* Scales a vector to unit length and returns its old length. A vector shorter than 0.0001 stays as it is and
   gives 0. This inline form of vector3f_normalize_get_length in render_light_setup.cpp adds the squares
   in a different order to match the original's code. */
static inline real normalize_inline(vector3f *vector)
{
	real m = (real)sqrt(vector->j * vector->j + (vector->i * vector->i + vector->k * vector->k));
	if (!(fabs(m) < k_real_math_minimum_length))
	{
		real inv = 1.f / m;
		vector->i = inv * vector->i;
		vector->j = inv * vector->j;
		vector->k = vector->k * inv;
		return m;
	}
	return 0.f;
}

static inline real dot3f(vector3f const *first, vector3f const *second)
{
	return first->i * second->i + first->j * second->j + first->k * second->k;
}

static inline real length_sq3f(vector3f const *vector)
{
	return vector->i * vector->i + vector->j * vector->j + vector->k * vector->k;
}

static inline void vector3d_from_points3d(point3f const *from, point3f const *to, vector3f *out)
{
	out->i = to->x - from->x;
	out->j = to->y - from->y;
	out->k = to->z - from->z;
}

static inline void vector2d_from_points2d(point2f const *from, point2f const *to, point2f *out)
{
	out->x = to->x - from->x;
	out->y = to->y - from->y;
}

__inline point3f *real_point3d_set(point3f *point, real x, real y, real z)
{
	point->x = x;
	point->y = y;
	point->z = z;
	return point;
}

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

real distance3d(point3f const *from, point3f const *to);

/* Returns the point's dot product with the plane normal minus d.
   With a unit normal this is the signed distance, positive on the side the normal points to. */
static inline real plane_distance_to_point(plane3f const *plane, point3f const *point)
{
	return plane->i * point->x + plane->j * point->y + plane->k * point->z - plane->d;
}

/* Scales a quaternion to unit length, or makes it the identity rotation if its length is 0. */
static __forceinline void quaternion_unit_or_identity(quaternionf *rotation)
{
	real length_squared = rotation->i * rotation->i + rotation->j * rotation->j +
		rotation->k * rotation->k + rotation->w * rotation->w;

	if (length_squared > 0.0f)
	{
		double scale = 1.0f / sqrt(length_squared);

		rotation->i = (real)(rotation->i * scale);
		rotation->j = (real)(rotation->j * scale);
		rotation->k = (real)(rotation->k * scale);
		rotation->w = (real)(rotation->w * scale);
	}
	else
	{
		rotation->i = 0.0f;
		rotation->j = 0.0f;
		rotation->k = 0.0f;
		rotation->w = 1.0f;
	}
}

/* The first two constants advance a random seed. The shift takes the high 16 bits of the seed,
   and the scale turns them into a fraction from 0 to 1. globals.h includes this header and declares
   the first three again in an enum. All four are undefined below.
   random_next and _random use opposite orders for the seed and multiplier to match the original's code.
   The two paths return the high half of the same new seed. */
#define k_random_multiplier 0x19660d
#define k_random_increment 0x3c6ef35f
#define k_random_result_shift 16
#define k_random_fraction_scale (1.f / 65535.f)

/* Steps a random seed and returns 16 random bits. */
static inline dword random_next(dword *seed)
{
	*seed = *seed * k_random_multiplier + k_random_increment;
	return *seed >> k_random_result_shift;
}

/* Returns a random index from 0 to range - 1 for a positive range.
   A zero range returns 0 and still advances the seed. */
static inline short random_index(dword *seed, short range)
{
	return (short)((random_next(seed) * range) >> k_random_result_shift);
}

/* Advances the seed and returns its high 16 bits, just like random_next.
   file and line have no effect. */
static inline dword _random(dword *seed, char const *file, long line)
{
	*seed = k_random_multiplier * *seed + k_random_increment;
	return *seed >> k_random_result_shift;
}

/* Steps the seed and returns a random real from 0 to 1, both included. */
static inline real random_next_real(dword *seed, char const *file, long line)
{
	return (real)_random(seed, file, line) * k_random_fraction_scale;
}

#undef k_random_multiplier
#undef k_random_increment
#undef k_random_result_shift
#undef k_random_fraction_scale

/* Returns true if the number is finite. Infinities and NaNs have every exponent bit set. */
static inline bool real_value_is_finite(real value)
{
	return (*(long *)&value & k_real_math_exponent_mask) != k_real_math_exponent_mask;
}

/* Returns a random real between the bounds and advances the seed once. Either endpoint is possible.
   file and line have no effect. */
real random_real_between(dword *seed, char const *file, long line, real lower_bound, real upper_bound);

#endif
