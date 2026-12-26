/* A ray clipped to a query box can ask the world's filter to test collection children. */

#ifndef HAVOK_BOUNDED_RAY_H
#define HAVOK_BOUNDED_RAY_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_bounded_ray
{
	__m128 from;
	__m128 to;
	bool filter_children;
	long collision_filter;
};

class c_query_callback;
struct s_havok_ray_filter_owner;
struct s_havok_bounded_ray_body;
struct s_vehicle_ray;

/* A box volume casts rays against the bodies whose bounds overlap it. */
class c_havok_bounds_volume_ray_query
{
public:
	char unknown0[8];
	s_havok_ray_filter_owner *filter_owner;
	char unknown0c[0x60 - 0xc];
	__m128 lower;
	__m128 upper;
	s_havok_bounded_ray_body **bodies;
	long body_count;

	void cast_ray(s_bounded_ray const *ray, c_query_callback *callback);

	/* Clamps the ray to the box and returns whether it hits a body of another component. */
	bool havok_bounded_ray_find_nearest(s_vehicle_ray *ray, long excluded_component);
};
CHECK_OFFSET(c_havok_bounds_volume_ray_query, lower, 0x60);
CHECK_OFFSET(c_havok_bounds_volume_ray_query, bodies, 0x80);

#endif
