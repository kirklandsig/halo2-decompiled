// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a triangle's description
// (three zero corners) in place, and creating a triangle from its
// description.
#include <new>
#include "havok_shape_base.h"
#if GAME_BUILD // for the table's slots below
#include "triangle_shape.h"
#endif

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float field_4;

	s_havok_radius_description();
};

struct s_havok_default_triangle_info : s_havok_radius_description
{
	__m128 corners[3];

	s_havok_default_triangle_info()
	{
		corners[0] = _mm_setzero_ps();
		corners[1] = _mm_setzero_ps();
		corners[2] = _mm_setzero_ps();
	}
};

// Constructs a triangle description with three zero corners and the default radius in the supplied storage.
// @retail 0x2fca80
void __cdecl havok_triangle_type_init_description(void *memory)
{
	new (memory) s_havok_default_triangle_info;
}

struct s_havok_triangle_creation_info : s_havok_rounded_primitive_settings
{
	__m128 third;
};

class c_havok_allocated_triangle : public c_havok_rounded_shape_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 corners[3];

	c_havok_allocated_triangle(s_havok_triangle_creation_info const &info) : c_havok_rounded_shape_base(info)
	{
		corners[0] = info.first;
		corners[1] = info.second;
		corners[2] = info.third;
	}
#if GAME_BUILD
	/* The physics calls a shape through its table, so the whole game needs retail's 16 slots (0x455e78): the
	   destructor and the tag triangle's fifteen (c_triangle_shape, table 0x456048). verified at 0x455e78 */
	/* 0x244930: a triangle that was given a name gives it up, and the block's size loses the name's bit */
	virtual ~c_havok_allocated_triangle()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			part()->c_a::v2(0);
		}
	}
	virtual unsigned int v1(char *buffer, unsigned int size) { return part()->c_a::v1(buffer, size); }
	virtual void v2(char const *name) { part()->c_a::v2(name); }
	virtual void *v3() { return part()->c_triangle_shape::v3(); }
	virtual void v4(dword unused) { part()->c_a::v4(unused); }
	virtual long shape_kind() const { return part()->c_triangle_shape::shape_kind(); }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const
	{
		part()->c_triangle_shape::get_bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const { return part()->c_convex_shape::reach(direction); }
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const
	{
		return part()->c_triangle_shape::cast_ray(input, output);
	}
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		part()->c_convex_shape::collect_hit(query, body, collector);
	}
	virtual s_havok_shape_vertex_layout get_descriptor() const { return part()->c_triangle_shape::get_descriptor(); }
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_triangle_shape::get_vertices(out); }
	virtual void get_support(__m128 const *direction, __m128 *out) const
	{
		part()->c_triangle_shape::get_support(direction, out);
	}
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const
	{
		part()->c_convex_shape::gather(offsets, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { part()->c_convex_shape::get_first_vertex(out); }
	virtual long vertex_count() const { return part()->c_triangle_shape::vertex_count(); }

private:
	c_triangle_shape *part() const
	{
		typedef char assert_same_places[offsetof(c_havok_allocated_triangle, radius) == offsetof(c_triangle_shape, radius) &&
			offsetof(c_havok_allocated_triangle, corners) == offsetof(c_triangle_shape, corners) &&
			sizeof(c_havok_allocated_triangle) == sizeof(c_triangle_shape) ? 1 : -1];
		return (c_triangle_shape *)(void *)this;
	}
#else
	virtual void slot_1() {}
#endif
};

// Allocates a triangle shape and copies its user value, radius and three corners from the description.
// @retail 0x2fcaf0
c_havok_allocated_triangle *__cdecl havok_triangle_type_create(s_havok_triangle_creation_info const &info)
{
	return new c_havok_allocated_triangle(info);
}
