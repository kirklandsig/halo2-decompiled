// @flags /O2 /GL-
// Havok stores a triangle's corners in local space. The shape description keeps those coordinates,
// while collision queries need an axis-aligned box around the transformed triangle.
#include "triangle_shape.h"

// This view also reads the radius as a float to expand the triangle bounds.
struct s_havok_shape_export_values
{
	long user_value;
	long radius_or_child;
};

class c_havok_shape_export_view
{
public:
	char field_0[0xc];
	float radius;

	void havok_shape_export_common_fields(s_havok_shape_export_values *out) const;
};

struct s_havok_triangle_description : s_havok_shape_export_values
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

class c_havok_triangle_description_source : public c_havok_shape_export_view
{
public:
	__m128 corners[3];

	void havok_triangle_export_description(s_havok_triangle_description *out) const;
};

// The first two fields hold the user value and radius. The three corners follow at byte offset 16.
// @retail 0x2fcb70
void c_havok_triangle_description_source::havok_triangle_export_description(s_havok_triangle_description *out) const
{
	havok_shape_export_common_fields(out);
	out->corners[0] = corners[0];
	out->corners[1] = corners[1];
	out->corners[2] = corners[2];
}

// The box extends beyond the outermost corners by the collision radius plus the query tolerance
// on both sides of each axis.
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
