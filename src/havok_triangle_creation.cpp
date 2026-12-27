// @flags /O2 /GL- /GX
// Havok builds triangle collision shapes at run time from a description that holds three corners,
// a collision radius and a user value.
#include <new>
#include "havok_sweep_settings.h"
#include "havok_shape_base.h"
#include "havok_triangle_creation.h"
#include "layout_checks.h"

#if GAME_BUILD
#include "triangle_shape.h"
#endif

// Initialization calls the radius constructor. Export copies the same fields as words
// in s_havok_triangle_description, with corners starting at byte 16.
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

// Initializes a triangle description in 64 bytes of caller-supplied storage.
// All three corners start at the origin. The user value starts at zero and the convex radius
// defaults to 0.05.
// @retail 0x2fca80
void __cdecl havok_triangle_type_init_description(void *memory)
{
	new (memory) s_havok_default_triangle_info;
}

// The creation callback reads the same three corners as first and second in the base
// settings and third here.
struct s_havok_triangle_creation_info : s_havok_rounded_primitive_settings
{
	__m128 third;
};

CHECK_OFFSET(s_havok_default_triangle_info, corners, 0x10);
CHECK_SIZE(s_havok_default_triangle_info, 0x40);
CHECK_SIZE(s_havok_triangle_creation_info, 0x40);

class c_havok_allocated_triangle : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	__m128 corners[3];

	c_havok_allocated_triangle(s_havok_triangle_creation_info const &info) : c_havok_rounded_shape_base(info)
	{
		corners[0] = info.first;
		corners[1] = info.second;
		corners[2] = info.third;
	}
#if GAME_BUILD
	/* Physics queries call through the virtual table, so the PC build supplies all 16 slots.
	   The original table at 0x455e78 has a destructor followed by the 15 methods from the
	   c_triangle_shape table at 0x456048. */

	/* Releases the triangle's registered name if it has one.
	   Bit 15 of the block size marks a triangle with a registered name. */
	virtual ~c_havok_allocated_triangle()
	{
		if (size_and_flags & k_havok_object_has_name_flag)
		{
			size_and_flags &= k_havok_object_size_mask;
			part()->c_havok_object_base::set_name(0);
		}
	}
	virtual unsigned int copy_name(char *buffer, unsigned int size) { return part()->c_havok_object_base::copy_name(buffer, size); }
	virtual void set_name(char const *name) { part()->c_havok_object_base::set_name(name); }
	virtual void *get_type_descriptor() { return part()->c_triangle_shape::get_type_descriptor(); }
	virtual void add_referenced_object(dword unused) { part()->c_havok_object_base::add_referenced_object(unused); }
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
	virtual long vertex_limit() const { return part()->c_triangle_shape::vertex_limit(); }

private:
	c_triangle_shape *part() const
	{
		CHECK_LAYOUT(offsetof(c_havok_allocated_triangle, radius) == offsetof(c_triangle_shape, radius) &&
			offsetof(c_havok_allocated_triangle, corners) == offsetof(c_triangle_shape, corners) &&
			sizeof(c_havok_allocated_triangle) == sizeof(c_triangle_shape));
		return (c_triangle_shape *)(void *)this;
	}
#else
	/* Holds the place of copy_name. Creation only stores the address of the table of methods, so the
	   others are left out here. */
	virtual void copy_name_slot() {}
#endif
};

// Builds a triangle shape from a filled description.
// @retail 0x2fcaf0
c_havok_allocated_triangle *__cdecl havok_triangle_type_create(s_havok_triangle_creation_info const &info)
{
	return new c_havok_allocated_triangle(info);
}
