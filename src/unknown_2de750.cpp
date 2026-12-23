// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-carrying object with
// two points, each with the radius in its fourth lane.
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

// @retail 0x2de750
two_point_2de750::two_point_2de750(radius_info_2de750 const &info) : radius_shape_2de750(info)
{
	first = info.first;
	((float *)&first)[3] = info.radius;
	second = info.second;
	((float *)&second)[3] = info.radius;
}

#if GAME_BUILD
/* The heap capsule's table (retail 0x455458), slots 1 to 15: the tag-placed
   segment's functions (c_part_c, table 0x455500, has the same fifteen), to
   which each slot hands the capsule; the two objects have the same layout
   from the user value on. The checker's build leaves this out: retail has
   no function of its own for these slots. */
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
