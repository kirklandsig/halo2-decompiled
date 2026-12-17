// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a radius-carrying object with
// two points from its description.
#include "shape_2de750.h"

#if GAME_BUILD
/* the types of the capsule's table slots, as physics_part_tables.h names
   them */
struct transform_2de0f0;
struct bounds_2de0f0;
struct answer_2deda0;
struct segment_2deda0;
struct hit_2deda0;
struct body_2df110;
class collector_2df110;
struct descriptor_2ddca0;
#endif

class two_point_2de750 : public radius_shape_2de750
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 first;
	__m128 second;

	two_point_2de750(radius_info_2de750 const &info);
#if GAME_BUILD
	/* retail's table 0x455458 has 16 slots: the destructor and the fifteen
	   below, which are the tag-placed segment's own (c_part_c, table
	   0x455500: the same entries in slots 1 to 15). unknown_2de750.cpp
	   defines them. The checker's build leaves them out, so nothing it
	   compiles changes. */
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(unsigned long value);
	virtual long shape_kind() const { return 7; }
	virtual void get_bounds(transform_2de0f0 const &transform, float tolerance, bounds_2de0f0 &out) const;
	virtual float reach(__m128 const *direction) const;
	virtual answer_2deda0 cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const;
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const;
	virtual descriptor_2ddca0 get_descriptor() const;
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
