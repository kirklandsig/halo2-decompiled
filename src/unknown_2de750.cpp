// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-carrying object with
// two points, each with the radius in its fourth lane.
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
	   retail's 16 slots (0x455458): the destructor and the tag-placed
	   segment's fifteen (c_part_c, table 0x455500), defined below. */
	/* 0x244930, as the sphere's (unknown_2deff0.cpp): a capsule that was given a name gives it up, and the
	   block's size loses the name's bit. verified at 0x455458 */
	virtual ~two_point_2de750()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			two_point_2de750::v2(0);
		}
	}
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

// @retail 0x2de750
two_point_2de750::two_point_2de750(radius_info_2de750 const &info) : radius_shape_2de750(info)
{
	first = info.first;
	((float *)&first)[3] = info.radius;
	second = info.second;
	((float *)&second)[3] = info.radius;
}

#if GAME_BUILD
/* The slots declared above. Retail has the tag-placed segment's functions
   there (c_part_c, table 0x455500), so each slot hands the capsule, which has
   the same layout from the user value on, to the segment's function. */
#include <stddef.h>
#include "physics_part_tables.h"
#include "sphere_2deda0.h"

/* as unknown_2ddca0.cpp has it */
struct descriptor_2ddca0
{
	long kind;
	bool flag;
	long stride;

	descriptor_2ddca0(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

typedef char assert_heap_capsule_radius[(offsetof(two_point_2de750, radius) == offsetof(c_part_c, radius)) ? 1 : -1];
typedef char assert_heap_capsule_first[(offsetof(two_point_2de750, first) == offsetof(c_part_c, field_10)) ? 1 : -1];
typedef char assert_heap_capsule_second[(offsetof(two_point_2de750, second) == offsetof(c_part_c, field_20)) ? 1 : -1];
typedef char assert_heap_capsule_size[(sizeof(two_point_2de750) == sizeof(c_part_c)) ? 1 : -1];

static inline c_part_c *heap_capsule_segment(two_point_2de750 const *capsule)
{
	return (c_part_c *)(void *)capsule;
}

/* slot 1, retail 0x2d7210 */
unsigned int two_point_2de750::v1(char *buffer, unsigned int size)
{
	return heap_capsule_segment(this)->c_part_registry::v1(buffer, size);
}

/* slot 2, retail 0x2d7240 */
void two_point_2de750::v2(char const *name)
{
	heap_capsule_segment(this)->c_part_registry::v2(name);
}

/* slot 3, retail 0x2df310 */
void *two_point_2de750::v3()
{
	return heap_capsule_segment(this)->c_part_c::v3();
}

/* slot 4, retail 0x72c70 */
void two_point_2de750::v4(unsigned long value)
{
	heap_capsule_segment(this)->c_part_registry::v4(value);
}

/* slot 6, retail 0x2de0f0 */
void two_point_2de750::get_bounds(transform_2de0f0 const &transform, float tolerance, bounds_2de0f0 &out) const
{
	heap_capsule_segment(this)->c_part_c::get_bounds(transform, tolerance, out);
}

/* slot 7, retail 0x2df0b0 */
float two_point_2de750::reach(__m128 const *direction) const
{
	return heap_capsule_segment(this)->c_radius_part::reach(direction);
}

/* slot 8, retail 0x2de1b0 */
answer_2deda0 two_point_2de750::cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const
{
	return heap_capsule_segment(this)->c_part_c::cast_ray(segment, hit);
}

/* slot 9, retail 0x2df110 */
void two_point_2de750::collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
{
	heap_capsule_segment(this)->c_radius_part::collect_hit(query, body, collector);
}

/* slot 10, retail 0x2ddca0 */
descriptor_2ddca0 two_point_2de750::get_descriptor() const
{
	return heap_capsule_segment(this)->c_part_c::get_descriptor();
}

/* slot 11, retail 0x2ddcc0 */
long *two_point_2de750::get_vertex_storage(long index)
{
	return heap_capsule_segment(this)->c_part_c::get_vertex_storage(index);
}

/* slot 12, retail 0x2ddd30 */
void two_point_2de750::get_support(__m128 const *direction, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_support(direction, out);
}

/* slot 13, retail 0x2dddb0 */
void two_point_2de750::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::gather(offsets, count, out);
}

/* slot 14, retail 0x1ee340 */
void two_point_2de750::get_first_vertex(__m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_first_vertex(out);
}
#endif
