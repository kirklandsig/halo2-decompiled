/* A ray collector receives the shape key and the hit normal in world space. */

#ifndef HAVOK_SHAPE_HIT_REPORT_H
#define HAVOK_SHAPE_HIT_REPORT_H

#include <xmmintrin.h>

struct s_havok_shape_cast_answer
{
	bool value;
};

struct s_havok_collected_hit
{
	__m128 normal;
	long shape_key;
	long hit_fraction; // Fraction of the ray length, stored as float bits.
};

struct s_havok_body_rotation_view
{
	char pad_0[0x20];
	__m128 rotation[3];
};

/* The collector reads the placement as a rotation. s_havok_swept_ray_body passes its address on as a word. */
struct s_havok_hit_body_view
{
	long shape;
	long key;
	s_havok_body_rotation_view *placement;
};

class c_havok_ray_hit_collector
{
public:
	virtual void add(s_havok_hit_body_view const *body, s_havok_collected_hit const *hit) {}

	long early_out_fraction; // Initial hit fraction, stored as float bits. Each shape decides how to use this limit.
};

/* The ray query calls cast_ray in slot 8 to test the shape before reporting a hit.
   The output pointer addresses the normal at the start of a complete s_havok_collected_hit.
   The caller sets hit_fraction to the collector's cutoff before calling cast_ray. */
class c_havok_castable_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_shape_cast_answer cast_ray(void const *query, __m128 *out) const
	{
		s_havok_shape_cast_answer found = { false };
		return found;
	}

	void havok_shape_report_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

#endif
