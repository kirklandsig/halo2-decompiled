// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a radius-carrying object with
// two points from its description.
#include "shape_2de750.h"

class two_point_2de750 : public radius_shape_2de750
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 first;
	__m128 second;

	two_point_2de750(radius_info_2de750 const &info);
#if GAME_BUILD
	/* The physics calls a shape through its table, so the whole game needs
	   retail's 16 slots (0x455458); unknown_2de750.cpp defines them. */
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(unsigned long value);
	virtual long shape_kind() const { return 7; }
	virtual void get_bounds(struct transform_2de0f0 const &transform, float tolerance, struct bounds_2de0f0 &out) const;
	virtual float reach(__m128 const *direction) const;
	virtual struct answer_2deda0 cast_ray(struct segment_2deda0 const *segment, struct hit_2deda0 *hit) const;
	virtual void collect_hit(void const *query, struct body_2df110 const *body, class collector_2df110 *collector) const;
	virtual struct descriptor_2ddca0 get_descriptor() const;
	virtual long *get_vertex_storage(long index);
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return 2; }
#endif
};

// @retail 0x2df320
two_point_2de750 *__cdecl function_2df320(radius_info_2de750 const &info)
{
	return new two_point_2de750(info);
}
