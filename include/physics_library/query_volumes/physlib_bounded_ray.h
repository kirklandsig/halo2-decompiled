/* A query volume keeps a list of the bodies whose bounds overlap it. A box volume can cast a ray against
   those bodies. The nearest-hit query first clamps each coordinate of both endpoints to the box, which can
   change the direction of the segment. */

#ifndef PHYSLIB_BOUNDED_RAY_H
#define PHYSLIB_BOUNDED_RAY_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_bounded_ray
{
	__m128 from;
	__m128 to;
	bool filter_children;  /* The world's filter decides about each child of a shape collection. */
	long collision_filter;
};

class c_query_callback;
struct s_physlib_ray_filter_owner;
struct s_physlib_bounded_ray_body;
struct s_vehicle_ray;

/* The part of a box volume that its ray casts read. */
class c_physlib_bounds_volume_ray_query
{
public:
	char unknown0[8];
	s_physlib_ray_filter_owner *filter_owner;
	char unknown0c[0x60 - 0xc];
	__m128 lower;
	__m128 upper;
	s_physlib_bounded_ray_body **bodies;
	long body_count;

	/* Casts the ray against every body in the list. The callback receives the hits. */
	void cast_ray(s_bounded_ray const *ray, c_query_callback *callback);

	/* Finds the nearest hit between the ray's two endpoints, both clamped to the box, and returns whether there
	   is one. ray receives the fraction of the clamped segment and the normal there. A hit at the far endpoint
	   does not count, nor one whose normal does not oppose the original direction. Bodies of
	   excluded_component, the physics of one object, are skipped. NONE skips none. */
	bool physlib_bounded_ray_find_nearest(s_vehicle_ray *ray, long excluded_component);
};
CHECK_OFFSET(c_physlib_bounds_volume_ray_query, lower, 0x60);
CHECK_OFFSET(c_physlib_bounds_volume_ray_query, bodies, 0x80);

#endif
