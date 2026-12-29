/* A ray collector receives the shape key and the hit normal in world space. */

#ifndef PHYSLIB_SHAPE_HIT_REPORT_H
#define PHYSLIB_SHAPE_HIT_REPORT_H

#include "physlib_query_transform.h"
#include <xmmintrin.h>

struct s_physlib_shape_cast_answer
{
	bool value;
};

struct s_physlib_collected_hit
{
	__m128 normal;
	long shape_key;
	long hit_fraction; // Fraction of the ray length, stored as float bits.
};

/* The body whose shape the ray tests, with the shape's key and the body's placement.
   The reported normal uses only the rotation axes of that placement.
   s_physlib_swept_ray_body passes the placement address as a word. */
struct s_physlib_hit_body_view
{
	long shape;
	long key; // Identifies the child in its parent shape, or -1 for a standalone shape.
	s_physlib_query_placement *placement;
};

class c_physlib_ray_hit_collector
{
public:
	virtual void add(s_physlib_hit_body_view const *body, s_physlib_collected_hit const *hit) {}

	long early_out_fraction; // Initial hit fraction, stored as float bits. Each shape decides how to use this limit.
};

/* Tests a ray against the shape and reports a hit to the collector.
   The ray query calls cast_ray in slot 8. A true value means the ray hits the shape.
   The cast writes the normal in the shape's local frame.
   The output pointer addresses the normal at the start of a complete s_physlib_collected_hit.
   The caller sets hit_fraction to the collector's cutoff before calling cast_ray.
   On a hit, physlib_shape_report_hit supplies the body's key, rotates the normal into world
   space and passes the hit to the collector. */
class c_physlib_castable_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual s_physlib_shape_cast_answer cast_ray(void const *query, __m128 *out) const
	{
		s_physlib_shape_cast_answer found = { false };
		return found;
	}

	void physlib_shape_report_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const;
};

#endif
