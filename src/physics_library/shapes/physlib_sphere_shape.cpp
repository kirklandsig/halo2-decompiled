// @flags /O2 /GL-
// Collision queries use this temporary sphere for a capsule end cap, a sphere of a multisphere
// or a small sphere around a query point.
// It has the same layout and radius offset as c_physics_sphere_shape in character and physics model tags.
// The casts let it reuse the methods of that class and its base, c_radius_tag_shape.
// Naming the class in each call prevents virtual dispatch back to the method here.
// physlib_multisphere_agent_cast.cpp defines type().
#include "physics_part_tables.h"
#include "physlib_swept_shape.h"
#include "physlib_referenced_objects.h"
#include "physlib_sphere_cast.h"
#include "base_definitions.h"
#include "layout_checks.h"

class c_physlib_sphere_shape : public c_physlib_typed_rounded_shape_base
{
public:
	c_physlib_sphere_shape(real sphere_radius);

	REFERENCED_SIZED_DELETE(k_physlib_shape_memory_tag)
	virtual void *get_type_descriptor() { return ((c_physics_sphere_shape *)this)->c_physics_sphere_shape::get_type_descriptor(); }
	virtual long type();
	virtual void get_bounds(s_physlib_shape_transform const &matrix, float tolerance, s_physlib_shape_bounds &out) const
	{
		((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_bounds(matrix, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const
	{
		return ((c_radius_tag_shape const *)this)->c_radius_tag_shape::reach(direction);
	}
	virtual s_physlib_sphere_cast_answer cast_ray(s_physlib_segment const *ray, s_physlib_sphere_ray_hit *hit) const
	{
		return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
	{
		((c_radius_tag_shape const *)this)->c_radius_tag_shape::collect_hit(query, body, collector);
	}
	virtual s_physlib_shape_vertex_layout get_descriptor() const
	{
		return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_descriptor();
	}
	virtual __m128 *get_vertices(__m128 *out) const
	{
		return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_vertices(out);
	}
	virtual void get_support(__m128 const *direction, __m128 *out) const
	{
		((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_support(direction, out);
	}
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const
	{
		((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::gather(indices, count, out);
	}
	virtual void get_first_vertex(__m128 *out) const
	{
		((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_first_vertex(out);
	}
	virtual long vertex_limit() const { return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::vertex_limit(); }
};

CHECK_LAYOUT(offsetof(c_physlib_sphere_shape, radius) == offsetof(c_physics_sphere_shape, radius));
CHECK_SIZE(c_physlib_sphere_shape, sizeof(c_physics_sphere_shape));

// @retail 0x2def90
c_physlib_sphere_shape::c_physlib_sphere_shape(real sphere_radius) : c_physlib_typed_rounded_shape_base(sphere_radius)
{
}
