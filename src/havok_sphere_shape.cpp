// @flags /O2 /GL-
// Collision queries can construct a temporary sphere with the layout of a sphere stored in a tag.
// Both use the same collision queries and store the radius at the same offset.
#include "physics_part_tables.h"
#include "havok_swept_shape.h"
#include "havok_sphere_cast.h"
#include "base_definitions.h"
#include "layout_checks.h"

struct s_havok_sphere_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_sphere_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

class c_havok_sphere_shape : public c_havok_sweep_radius_base
{
public:
	c_havok_sphere_shape(real sphere_radius);

	REFERENCED_SIZED_DELETE(0x22)
	virtual void *get_type_descriptor() { return ((c_physics_sphere_shape *)this)->c_physics_sphere_shape::get_type_descriptor(); }
	virtual long type();
	virtual void get_bounds(s_havok_shape_transform const &matrix, float tolerance, s_havok_shape_bounds &out) const
	{
		((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::get_bounds(matrix, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const
	{
		return ((c_radius_part const *)this)->c_radius_part::reach(direction);
	}
	virtual s_havok_sphere_cast_answer cast_ray(s_havok_sphere_cast_segment const *ray, s_havok_sphere_ray_hit *hit) const
	{
		return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::cast_ray(ray, hit);
	}
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
	{
		((c_radius_part const *)this)->c_radius_part::collect_hit(query, body, collector);
	}
	virtual s_havok_sphere_vertex_layout get_descriptor() const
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
	virtual long vertex_count() const { return ((c_physics_sphere_shape const *)this)->c_physics_sphere_shape::vertex_count(); }
};

CHECK_LAYOUT(offsetof(c_havok_sphere_shape, radius) == offsetof(c_physics_sphere_shape, radius));
CHECK_SIZE(c_havok_sphere_shape, sizeof(c_physics_sphere_shape));

// @retail 0x2def90
c_havok_sphere_shape::c_havok_sphere_shape(real sphere_radius) : c_havok_sweep_radius_base(sphere_radius)
{
}
