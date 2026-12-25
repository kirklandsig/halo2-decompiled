// Havok (third-party physics library): a collision shape made of up to eight spheres, and the version of it
// that the physics models hold.

#ifndef SPHERE_SET_SHAPE_H
#define SPHERE_SET_SHAPE_H

#include "convex_shape_queries.h"
#include "layout_checks.h"

struct s_havok_multisphere_transform;
struct s_havok_multisphere_bounds;
struct s_havok_multisphere_ray_body;
class c_havok_multisphere_hit_collector;

// Whether a query has hit the shape.
struct s_havok_sphere_set_hit
{
	char value;

	s_havok_sphere_set_hit(bool value_) : value((char)value_) {}
};

// Each entry of spheres holds a centre, with the radius in the fourth component.
struct c_sphere_set_shape : c_model_shape
{
	union { long count; long sphere_count; };
	__m128 spheres[8];

	c_sphere_set_shape() {}
	c_sphere_set_shape(void *owner) : c_model_shape(owner) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return 9; }
	virtual void get_bounds(s_havok_multisphere_transform const *transform, float tolerance, s_havok_multisphere_bounds *out) const;
	virtual float reach(__m128 const &direction) const;
	virtual s_havok_sphere_set_hit cast_ray(void const *query, __m128 *out) const;
	virtual void collect_hit(void const *query, s_havok_multisphere_ray_body const *body, c_havok_multisphere_hit_collector *collector) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);
};

// The shape in a physics model. Its reference count starts at 0x80, as that of the other shapes there does.
struct c_physics_model_sphere_set : c_sphere_set_shape
{
	c_physics_model_sphere_set() { reference_count = 0x80; }
	c_physics_model_sphere_set(void *owner) : c_sphere_set_shape(owner) { reference_count = 0x80; }
	virtual ~c_physics_model_sphere_set();
};

CHECK_OFFSET(c_sphere_set_shape, count, 0xc);
CHECK_OFFSET(c_sphere_set_shape, spheres, 0x10);
CHECK_SIZE(c_physics_model_sphere_set, 0x90);

#endif
