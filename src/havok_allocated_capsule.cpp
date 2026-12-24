// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-carrying object with
// two points, each with the radius in its fourth lane.
#include "havok_shape_base.h"

class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
#if GAME_BUILD
	/* The physics calls a shape through its table, so the whole game needs
	   retail's 16 slots (0x455458): the destructor and the tag-placed
	   segment's fifteen (c_part_c, table 0x455500), defined below. */
	/* 0x244930, as the sphere's (havok_allocated_sphere.cpp): a capsule that was given a name gives it up, and the
	   block's size loses the name's bit. verified at 0x455458 */
	virtual ~c_havok_allocated_capsule()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			c_havok_allocated_capsule::v2(0);
		}
	}
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(unsigned long value);
	virtual long shape_kind() const { return 7; }
	virtual void get_bounds(struct s_havok_shape_transform const &transform, float tolerance, struct s_havok_shape_bounds &out) const;
	virtual float reach(__m128 const *direction) const;
	virtual struct s_havok_sphere_cast_answer cast_ray(struct s_havok_sphere_cast_segment const *segment, struct s_havok_sphere_ray_hit *hit) const;
	virtual void collect_hit(void const *query, struct s_havok_hit_body_view const *body, class c_havok_ray_hit_collector *collector) const;
	virtual struct s_havok_capsule_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const { return 2; }
#endif
};

// Represents a capsule on the heap: two end points with the radius in the fourth term of each.
// @retail 0x2de750
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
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
#include "havok_sphere_cast.h"

/* as havok_capsule_vertex_layout.cpp has it */
struct s_havok_capsule_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_capsule_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

typedef char assert_heap_capsule_radius[(offsetof(c_havok_allocated_capsule, radius) == offsetof(c_part_c, radius)) ? 1 : -1];
typedef char assert_heap_capsule_first[(offsetof(c_havok_allocated_capsule, first) == offsetof(c_part_c, endpoint_a)) ? 1 : -1];
typedef char assert_heap_capsule_second[(offsetof(c_havok_allocated_capsule, second) == offsetof(c_part_c, endpoint_b)) ? 1 : -1];
typedef char assert_heap_capsule_size[(sizeof(c_havok_allocated_capsule) == sizeof(c_part_c)) ? 1 : -1];

static inline c_part_c *heap_capsule_segment(c_havok_allocated_capsule const *capsule)
{
	return (c_part_c *)(void *)capsule;
}

/* slot 1, retail 0x2d7210 */
unsigned int c_havok_allocated_capsule::v1(char *buffer, unsigned int size)
{
	return heap_capsule_segment(this)->c_part_registry::v1(buffer, size);
}

/* slot 2, retail 0x2d7240 */
void c_havok_allocated_capsule::v2(char const *name)
{
	heap_capsule_segment(this)->c_part_registry::v2(name);
}

/* slot 3, retail havok_capsule_get_type */
void *c_havok_allocated_capsule::v3()
{
	return heap_capsule_segment(this)->c_part_c::v3();
}

/* slot 4, retail callback_ignore_argument */
void c_havok_allocated_capsule::v4(unsigned long value)
{
	heap_capsule_segment(this)->c_part_registry::v4(value);
}

/* slot 6, retail 0x2de0f0 */
void c_havok_allocated_capsule::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	heap_capsule_segment(this)->c_part_c::get_bounds(transform, tolerance, out);
}

/* slot 7, retail 0x2df0b0 */
float c_havok_allocated_capsule::reach(__m128 const *direction) const
{
	return heap_capsule_segment(this)->c_radius_part::reach(direction);
}

/* slot 8, retail havok_capsule_cast_segment */
s_havok_sphere_cast_answer c_havok_allocated_capsule::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return heap_capsule_segment(this)->c_part_c::cast_ray(segment, hit);
}

/* slot 9, retail havok_shape_report_hit */
void c_havok_allocated_capsule::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	heap_capsule_segment(this)->c_radius_part::collect_hit(query, body, collector);
}

/* slot 10, retail 0x2ddca0 */
s_havok_capsule_vertex_layout c_havok_allocated_capsule::get_descriptor() const
{
	return heap_capsule_segment(this)->c_part_c::get_descriptor();
}

/* slot 11, retail 0x2ddcc0 */
long *c_havok_allocated_capsule::get_vertex_storage(long index)
{
	return heap_capsule_segment(this)->c_part_c::get_vertex_storage(index);
}

/* slot 12, retail 0x2ddd30 */
void c_havok_allocated_capsule::get_support(__m128 const *direction, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_support(direction, out);
}

/* slot 13, retail 0x2dddb0 */
void c_havok_allocated_capsule::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::gather(offsets, count, out);
}

/* slot 14, retail 0x1ee340 */
void c_havok_allocated_capsule::get_first_vertex(__m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_first_vertex(out);
}
#endif
