// @flags /O2 /GL-
// Havok (third-party physics library): a capsule on the heap, built from a description: two end points and
// a radius.
#include "havok_shape_base.h"

class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
#if GAME_BUILD
	/* The physics calls a shape through its table of 16 virtual functions, so the PC version declares them
	   all: the destructor and the fifteen of c_part_c, the capsule inside tag data. */
	/* Bit 0x8000 of memory_size says that the capsule was given a name. The name is given up here, and the
	   bit is cleared so that the block is released with its true size. */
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

// The fourth term of each end point also holds the radius.
// @retail 0x2de750
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
	first = info.first;
	((float *)&first)[3] = info.radius;
	second = info.second;
	((float *)&second)[3] = info.radius;
}

#if GAME_BUILD
/* The original capsule uses the virtual functions of c_part_c and its bases. The PC version returns
   the shape kind and vertex count directly. The other queries can use the same functions as c_part_c
   because the two layouts agree from the user value onward. */
#include <stddef.h>
#include "physics_part_tables.h"
#include "havok_sphere_cast.h"

/* The descriptor matches the definition in havok_capsule_vertex_layout.cpp. */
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

unsigned int c_havok_allocated_capsule::v1(char *buffer, unsigned int size)
{
	return heap_capsule_segment(this)->c_part_registry::v1(buffer, size);
}

void c_havok_allocated_capsule::v2(char const *name)
{
	heap_capsule_segment(this)->c_part_registry::v2(name);
}

void *c_havok_allocated_capsule::v3()
{
	return heap_capsule_segment(this)->c_part_c::v3();
}

void c_havok_allocated_capsule::v4(unsigned long value)
{
	heap_capsule_segment(this)->c_part_registry::v4(value);
}

void c_havok_allocated_capsule::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	heap_capsule_segment(this)->c_part_c::get_bounds(transform, tolerance, out);
}

float c_havok_allocated_capsule::reach(__m128 const *direction) const
{
	return heap_capsule_segment(this)->c_radius_part::reach(direction);
}

s_havok_sphere_cast_answer c_havok_allocated_capsule::cast_ray(s_havok_sphere_cast_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	return heap_capsule_segment(this)->c_part_c::cast_ray(segment, hit);
}

void c_havok_allocated_capsule::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	heap_capsule_segment(this)->c_radius_part::collect_hit(query, body, collector);
}

s_havok_capsule_vertex_layout c_havok_allocated_capsule::get_descriptor() const
{
	return heap_capsule_segment(this)->c_part_c::get_descriptor();
}

long *c_havok_allocated_capsule::get_vertex_storage(long index)
{
	return heap_capsule_segment(this)->c_part_c::get_vertex_storage(index);
}

void c_havok_allocated_capsule::get_support(__m128 const *direction, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_support(direction, out);
}

void c_havok_allocated_capsule::gather(unsigned short const *offsets, int count, __m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::gather(offsets, count, out);
}

void c_havok_allocated_capsule::get_first_vertex(__m128 *out) const
{
	heap_capsule_segment(this)->c_part_c::get_first_vertex(out);
}
#endif
