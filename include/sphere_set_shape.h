/* A vehicle or physics model can use up to eight spheres as one collision shape.
   A ray hit identifies the sphere it entered first. */

#ifndef SPHERE_SET_SHAPE_H
#define SPHERE_SET_SHAPE_H

#include "convex_shape_queries.h"
#include "layout_checks.h"

struct s_havok_multisphere_transform;
struct s_havok_multisphere_bounds;
struct s_havok_multisphere_ray_body;
class c_havok_multisphere_hit_collector;

/* A ray query returns one byte indicating whether it found a nearer hit. */
struct s_havok_sphere_set_hit
{
	char value;

	s_havok_sphere_set_hit(bool hit) : value((char)hit) {}
};

/* The model stores each local centre with the sphere radius in the fourth lane. */
struct c_sphere_set_shape : c_model_shape
{
	enum { k_havok_sphere_set_capacity = 8, _havok_shape_kind_sphere_set = 9 };

	union
	{
		long count;
		long sphere_count;
	};
	__m128 spheres[k_havok_sphere_set_capacity];

	c_sphere_set_shape() {}
	c_sphere_set_shape(void *owner) : c_model_shape(owner) {}

	/* Return the shared description of the sphere array. */
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_kind_sphere_set; }

	/* Enclose all transformed spheres and expand each side by tolerance. */
	virtual void get_bounds(s_havok_multisphere_transform const *transform, float tolerance,
		s_havok_multisphere_bounds *out) const;

	/* Project the bounding box onto direction. */
	virtual float reach(__m128 const &direction) const;

	/* The hit record at out starts with a local normal, sphere index and cutoff fraction.
	   Return true for a nearer entry before the segment end. Ignore tangencies and exits. */
	virtual s_havok_sphere_set_hit cast_ray(void const *query, __m128 *out) const;

	/* Report the nearest entry before the collector cutoff with a world normal and sphere index. */
	virtual void collect_hit(void const *query, s_havok_multisphere_ray_body const *body,
		c_havok_multisphere_hit_collector *collector) const;

	/* Return the sphere count and stride in bytes. */
	virtual s_havok_shape_vertex_layout get_descriptor() const;

	/* Return the first sphere regardless of index. */
	virtual long *get_vertex_storage(long index);
};

/* Physics models construct these shapes in place, with an optional pointer to the owning tag element. */
struct c_physics_model_sphere_set : c_sphere_set_shape
{
	enum { k_initial_reference_count = 0x80 };

	c_physics_model_sphere_set() { reference_count = k_initial_reference_count; }
	c_physics_model_sphere_set(void *owner) : c_sphere_set_shape(owner)
	{
		reference_count = k_initial_reference_count;
	}
	virtual ~c_physics_model_sphere_set();
};

CHECK_OFFSET(c_sphere_set_shape, count, 0xc);
CHECK_OFFSET(c_sphere_set_shape, spheres, 0x10);
CHECK_SIZE(c_physics_model_sphere_set, 0x90);

#endif
