// @flags /O2 /GL-
// The physics library stores a triangle's corners in local space. The shape description keeps those
// coordinates, while collision queries need an axis-aligned box around the transformed triangle.
#include "layout_checks.h"
#include "triangle_shape.h"
#include "physlib_triangle_export.h"
#include "physlib_query_transform.h"

// The description that the export fills. The radius is copied as a word. Creation reads it as a float
// and takes the first two corners from the base of s_physlib_triangle_creation_info.
struct s_physlib_triangle_description : s_physlib_shape_export_values
{
	char corner_alignment_padding[8];
	__m128 corners[3];
};

CHECK_OFFSET(s_physlib_triangle_description, corners, 0x10);
CHECK_SIZE(s_physlib_triangle_description, 0x40);

struct s_physlib_triangle_bound_vector
{
	__m128 value;

	void add(__m128 const &other)
	{
		value = _mm_add_ps(value, other);
	}
};

struct s_physlib_convex_shape_bounds
{
	__m128 minimum;
	s_physlib_triangle_bound_vector maximum;
};

// Copies the triangle's user value, radius and three corners into the description.
// @retail 0x2fcb70
void c_physlib_triangle_description_source::physlib_triangle_export_description(s_physlib_triangle_description *out) const
{
	physlib_shape_export_common_fields(out);
	out->corners[0] = corners[0];
	out->corners[1] = corners[1];
	out->corners[2] = corners[2];
}

// Gives the axis-aligned box around the transformed triangle. The box extends beyond the outermost
// corners by the collision radius plus the query tolerance on both sides of each axis.
// @retail 0x2fcba0
void c_triangle_shape::get_bounds(const void *transform, float tolerance, s_physlib_convex_shape_bounds *out) const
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
