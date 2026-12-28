/* Collision queries express one shape in another's frame. These records hold the frames, the points and
   directions moved between them and the settings of a query. */

#ifndef HAVOK_QUERY_TRANSFORM_H
#define HAVOK_QUERY_TRANSFORM_H

#include "layout_checks.h"
#include "havok_matrix_compare.h"
#include <xmmintrin.h>

enum { k_havok_query_axis_count = 3 };

/* A query placement consists of three rotation columns and an origin. */
struct c_query_transform
{
	__m128 axes[k_havok_query_axis_count];
	__m128 position;

	/* Express the source placement in the reference frame. The reference axes must be
	   orthonormal because the inverse uses the transpose. The result must be separate from reference. */
	void inverse_product(const c_query_transform *reference, const c_query_transform *source);

	/* Returns the point after rotating it and adding the translation.
	   Each splat copies one coordinate to all four lanes to scale its axis. */
	__m128 apply(__m128 const &point) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(point, point, k_havok_splat_z)), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(point, point, k_havok_splat_y));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(point, point, k_havok_splat_x));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}

	/* Returns the rotated direction without adding the origin. */
	__m128 rotate(__m128 const &direction) const
	{
		__m128 z = _mm_mul_ps(axes[2], _mm_shuffle_ps(direction, direction, k_havok_splat_z));
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(direction, direction, k_havok_splat_y));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(direction, direction, k_havok_splat_x));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

/* The query keeps the rotated direction here. Only the rotation columns contribute. */
struct s_havok_turned_direction
{
	__m128 value;
	/* Stores the direction after turning it by the matrix. */
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	/* Stores the dot product of the direction with each of the three matrix columns.
	   For an inverse rotation, the axes must be orthonormal. The transpose then gives
	   the direction in the matrix's local frame. The penetration search also uses
	   this operation to project three corner offsets onto a face normal. */
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

/* Stores the point in the destination frame of the supplied transform.
   That frame can be world space or another shape's local frame. */
struct c_transformed_point
{
	__m128 value;
	/* Rotates the point and adds the translation. matrix points to a c_query_transform. */
	void transform(void const *matrix, __m128 const *point);
};

/* Holds a point after its move from world space to local space. */
struct c_query_point
{
	__m128 value;

	/* Converts a world point to local coordinates. It subtracts the translation, then projects the difference
	   onto the three axes, which must be orthonormal. */
	void inverse_transform(const c_query_transform *matrix, const __m128 *point);
};

/* Each body's motion supplies its previous and current centers of mass in world space and its current
   transform. The position in the transform is the body's origin, not its center of mass.
   A placed query keeps its bounds in place of the centers. */
struct s_havok_query_placement
{
	__m128 previous_center; // Fourth lane holds the distance swept by rotation.
	__m128 current_center; // Fourth lane holds the sweep fraction, the part of the step completed.
	c_query_transform transform;
};
CHECK_OFFSET(s_havok_query_placement, transform, 0x20);

/* The lower and upper corners of a box along the axes of its frame. */
struct s_havok_bounds
{
	__m128 lower;
	__m128 upper;
};

/* The two endpoints give the path of a cast. A shape can store rays in its own frame.
   The multiray query transforms both endpoints into the target shape's frame before casting. */
struct s_havok_segment
{
	__m128 start;
	__m128 end;
};

/* The settings of a query. A contact counts while its separation is below the tolerance. */
struct s_havok_contact_query_input
{
	void *dispatcher; /* The collision dispatcher, which picks a query by the two shape types. */
	void *filter; /* The filter that decides which shapes can meet. */
	float tolerance;
};

#endif
