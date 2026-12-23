// @flags /O2 /GL-
// Havok (third-party physics library): builds a radius-only object from its
// description.
#include "shape_2de750.h"
#if GAME_BUILD
#include "physics_part_tables.h"
#include "sphere_2deda0.h"

/* as unknown_2decd0.cpp has it */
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
#endif

class radius_only_2deff0 : public radius_shape_2de750
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	radius_only_2deff0(radius_info_2de750 const &info);
#if GAME_BUILD
	/* Retail's table 0x455418 has 16 slots: the destructor and the fifteen below, the tag sphere's own
	   (c_part_a, table 0x4554c0). The checker's build leaves them out, so nothing it compiles changes.
	   verified at 0x455418 */
	/* 0x244930: a sphere that was given a name gives it up, and the block's size loses the name's bit */
	virtual ~radius_only_2deff0()
	{
		if (memory_size & 0x8000)
		{
			memory_size &= 0x7fff;
			part()->c_part_registry::v2(0);
		}
	}
	virtual unsigned int v1(char *buffer, unsigned int size) { return part()->c_part_registry::v1(buffer, size); }
	virtual void v2(char const *name) { part()->c_part_registry::v2(name); }
	virtual void *v3() { return part()->c_part_a::v3(); }
	virtual void v4(dword value) { part()->c_part_registry::v4(value); }
	virtual long shape_kind() const { return part()->c_part_a::shape_kind(); }
	virtual void get_bounds(transform_2de0f0 const &transform, float tolerance, bounds_2de0f0 &out) const
	{
		part()->c_part_a::get_bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const { return part()->c_radius_part::reach(direction); }
	virtual answer_2deda0 cast_ray(segment_2deda0 const *segment, hit_2deda0 *hit) const
	{
		return part()->c_part_a::cast_ray(segment, hit);
	}
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
	{
		part()->c_radius_part::collect_hit(query, body, collector);
	}
	virtual descriptor_2decd0 get_descriptor() const { return part()->c_part_a::get_descriptor(); }
	virtual __m128 *get_vertices(__m128 *out) const { return part()->c_part_a::get_vertices(out); }
	virtual void get_support(__m128 const *direction, __m128 *out) const { part()->c_part_a::get_support(direction, out); }
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		part()->c_part_a::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const { part()->c_part_a::get_first_vertex(out); }
	virtual long vertex_count() const { return part()->c_part_a::vertex_count(); }

private:
	c_part_a *part() const { return (c_part_a *)(void *)this; }
#endif
};
#if GAME_BUILD
typedef char assert_heap_sphere_radius[offsetof(radius_only_2deff0, radius) == offsetof(c_part_a, radius) ? 1 : -1];
typedef char assert_heap_sphere_size[sizeof(radius_only_2deff0) == sizeof(c_part_a) ? 1 : -1];
#endif

// @retail 0x2deff0
radius_only_2deff0::radius_only_2deff0(radius_info_2de750 const &info) : radius_shape_2de750(info)
{
}
