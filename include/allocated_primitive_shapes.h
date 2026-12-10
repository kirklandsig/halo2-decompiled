#ifndef ALLOCATED_PRIMITIVE_SHAPES_H
#define ALLOCATED_PRIMITIVE_SHAPES_H

#include "allocated_hull_shape.h"
#include "box_shape.h"
#include "sphere_set_shape.h"

struct points_info_2fca10 : shape_info_2de750
{
	__m128 const *points;
	long count;
};

// A heap sphere set has the same eight centre/radius vectors as a tag sphere set.
class points_2fca10 : public c_shape_query_base
{
public:
	typedef c_shape_query_base shape_2de750;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, function_1c2560)

	long count;
	__m128 points[8];
	points_2fca10(points_info_2fca10 const &info);

	virtual void *v3();
	virtual long shape_kind() const { return 9; }
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *out) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;
	virtual descriptor_2fcb50 get_descriptor() const;
	virtual long *get_vertex_storage(long index);
};

// The heap box constructs its convex prefix before installing its sixteen slots.
class box_2fe6d0 : public c_allocated_convex_shape
{
public:
	typedef c_allocated_convex_shape radius_shape_2de750;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, function_1c2560)

	__m128 half_extents;
	box_2fe6d0(radius_info_2de750 const &info);

	virtual void *v3();
	virtual long shape_kind() const { return 6; }
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *out) const;
	virtual descriptor_2fd210 get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_2fd230 *out) const;
};

typedef char assert_allocated_sphere_count[offsetof(points_2fca10, count) == offsetof(c_sphere_set_shape, count) ? 1 : -1];
typedef char assert_allocated_sphere_data[offsetof(points_2fca10, points) == offsetof(c_sphere_set_shape, spheres) ? 1 : -1];
typedef char assert_allocated_sphere_size[sizeof(points_2fca10) == 0x90 ? 1 : -1];
typedef char assert_allocated_box_data[offsetof(box_2fe6d0, half_extents) == offsetof(c_box_shape, half_extents) ? 1 : -1];
typedef char assert_allocated_box_size[sizeof(box_2fe6d0) == 0x20 ? 1 : -1];

#endif
