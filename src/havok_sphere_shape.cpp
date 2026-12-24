// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-only object, from a
// radius alone.
#include "physics_part_tables.h"
#include "child_shape_2dbfc0.h"
#include "sphere_2deda0.h"
#include "unknown_11c920.h"

struct descriptor_2decd0
{
	long kind;
	bool flag;
	long stride;

	descriptor_2decd0(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

// The allocated sphere has the same radius and queries as the tag sphere.
class c_2def90 : public radius_base_2dbfc0
{
public:
	c_2def90(real arg_0);

	REFERENCED_SIZED_DELETE(0x22)
	virtual void *v3() { return ((c_part_a *)this)->c_part_a::v3(); }
	virtual long type();
	virtual void get_bounds(transform_2de0f0 const &matrix, float tolerance, bounds_2de0f0 &out) const
	{
		((c_part_a const *)this)->c_part_a::get_bounds(matrix, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const
	{
		return ((c_radius_part const *)this)->c_radius_part::reach(direction);
	}
	virtual answer_2deda0 cast_ray(segment_2deda0 const *ray, hit_2deda0 *hit) const
	{
		return ((c_part_a const *)this)->c_part_a::cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
	{
		((c_radius_part const *)this)->c_radius_part::collect_hit(query, body, collector);
	}
	virtual descriptor_2decd0 get_descriptor() const { return ((c_part_a const *)this)->c_part_a::get_descriptor(); }
	virtual __m128 *get_vertices(__m128 *out) const { return ((c_part_a const *)this)->c_part_a::get_vertices(out); }
	virtual void get_support(__m128 const *direction, __m128 *out) const
	{
		((c_part_a const *)this)->c_part_a::get_support(direction, out);
	}
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		((c_part_a const *)this)->c_part_a::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { ((c_part_a const *)this)->c_part_a::get_first_vertex(out); }
	virtual long vertex_count() const { return ((c_part_a const *)this)->c_part_a::vertex_count(); }
};

typedef char assert_sphere_radius_offset[(offsetof(c_2def90, radius) == offsetof(c_part_a, radius)) ? 1 : -1];
typedef char assert_sphere_size[(sizeof(c_2def90) == sizeof(c_part_a)) ? 1 : -1];

// @retail 0x2def90
c_2def90::c_2def90(real arg_0) : radius_base_2dbfc0(arg_0)
{
}
