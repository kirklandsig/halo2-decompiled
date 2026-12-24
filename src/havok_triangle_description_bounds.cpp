// @flags /O2 /GL-
// Havok (third-party physics library): a triangle's description out (the
// base's values, then its three corners), and its bounding box under a
// transform, grown by its radius plus a tolerance.
#include "triangle_shape.h"

struct s_havok_rounded_shape_values
{
	long field_0;
	long field_4;
};

class c_havok_rounded_shape_view
{
public:
	char field_0[0xc];
	// copied out as the description's second value; a radius here
	float radius;

	void havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const;
};

struct s_havok_triangle_description : s_havok_rounded_shape_values
{
	char field_8[8];
	__m128 corners[3];
};

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

struct s_havok_triangle_bound_vector
{
	__m128 value;

	void add(__m128 const &other)
	{
		value = _mm_add_ps(value, other);
	}
};

struct s_havok_convex_shape_bounds
{
	__m128 minimum;
	s_havok_triangle_bound_vector maximum;
};

class c_havok_triangle_description_source : public c_havok_rounded_shape_view
{
public:
	__m128 corners[3];

	void havok_triangle_export_description(s_havok_triangle_description *out) const;
};

// Copies the user value, radius and three triangle vertices into a shape description.
// @retail 0x2fcb70
void c_havok_triangle_description_source::havok_triangle_export_description(s_havok_triangle_description *out) const
{
	havok_shape_export_common_fields(out);
	out->corners[0] = corners[0];
	out->corners[1] = corners[1];
	out->corners[2] = corners[2];
}

// @retail 0x2fcba0
void c_triangle_shape::get_bounds(const void *transform, float tolerance, s_havok_convex_shape_bounds *out) const
{
	c_transformed_point a;
	__m128 grow = _mm_set1_ps(tolerance + radius);
	c_transformed_point b;
	c_transformed_point c;
	a.transform(transform, &corners[0]);
	b.transform(transform, &corners[1]);
	c.transform(transform, &corners[2]);
	__m128 minimum = _mm_min_ps(_mm_min_ps(a.value, b.value), c.value);
	__m128 maximum = _mm_max_ps(_mm_max_ps(a.value, b.value), c.value);
	out->maximum.value = maximum;
	out->minimum = _mm_sub_ps(minimum, grow);
	out->maximum.add(grow);
}
