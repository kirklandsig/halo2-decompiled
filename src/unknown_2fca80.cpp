// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a triangle's description
// (three zero corners) in place, and creating a triangle from its
// description.
#include <new>
#include "shape_2de750.h"
#if GAME_BUILD
#include "triangle_shape.h"
#endif

struct class_2df1e0
{
	long field_0;

	class_2df1e0();
};

struct class_2df1d0 : class_2df1e0
{
	class_2df1d0();
};

struct class_2df1a0 : class_2df1d0
{
	float field_4;

	class_2df1a0();
};

struct triangle_description_2fca80 : class_2df1a0
{
	__m128 corners[3];

	triangle_description_2fca80()
	{
		corners[0] = _mm_setzero_ps();
		corners[1] = _mm_setzero_ps();
		corners[2] = _mm_setzero_ps();
	}
};

// @retail 0x2fca80
void __cdecl function_2fca80(void *memory)
{
	new (memory) triangle_description_2fca80;
}

struct triangle_info_2fcaf0 : radius_info_2de750
{
	__m128 third;
};

class triangle_2fcaf0 : public radius_shape_2de750
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	__m128 corners[3];

	triangle_2fcaf0(triangle_info_2fcaf0 const &info) : radius_shape_2de750(info)
	{
		corners[0] = info.first;
		corners[1] = info.second;
		corners[2] = info.third;
	}
#if GAME_BUILD
	/* Retail's table 0x455e78 has 16 slots: the destructor and the fifteen below, the tag triangle's own
	   (c_triangle_shape, table 0x456048). The checker's build leaves them out, so nothing it compiles changes.
	   verified at 0x455e78 */
	/* 0x244930: a triangle that was given a name gives it up, and the block's size loses the name's bit */
	virtual ~triangle_2fcaf0()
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
	virtual void get_bounds(void const *transform, float tolerance, box_2fcba0 *out) const
	{
		part()->c_triangle_shape::get_bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const { return part()->c_convex_shape::reach(direction); }
	virtual hit_2fcc80 cast_ray(ray_input_2fcc80 const *input, ray_output_2fcc80 *output) const
	{
		return part()->c_triangle_shape::cast_ray(input, output);
	}
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
	{
		part()->c_convex_shape::collect_hit(query, body, collector);
	}
	virtual descriptor_2fcb50 get_descriptor() const { return part()->c_triangle_shape::get_descriptor(); }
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
	c_triangle_shape *part() const { return (c_triangle_shape *)(void *)this; }
#else
	virtual void slot_1() {}
#endif
};
#if GAME_BUILD
typedef char assert_heap_triangle_fields[
	offsetof(triangle_2fcaf0, radius) == offsetof(c_triangle_shape, radius) &&
	offsetof(triangle_2fcaf0, corners) == offsetof(c_triangle_shape, corners) ? 1 : -1];
typedef char assert_heap_triangle_size[sizeof(triangle_2fcaf0) == sizeof(c_triangle_shape) ? 1 : -1];
#endif

// @retail 0x2fcaf0
triangle_2fcaf0 *__cdecl function_2fcaf0(triangle_info_2fcaf0 const &info)
{
	return new triangle_2fcaf0(info);
}
