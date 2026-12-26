/* A vehicle or physics model can use up to eight spheres as one collision shape.
   A ray hit identifies the sphere it entered first. */

#ifndef SPHERE_SET_SHAPE_H
#define SPHERE_SET_SHAPE_H

#include "convex_shape_queries.h"
#include "havok_shape_type_names.h"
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
	enum { k_havok_sphere_set_capacity = 8 };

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
	virtual long shape_kind() const { return _havok_shape_type_multisphere; }

	/* Enclose all transformed spheres and expand each side by tolerance. */
	virtual void get_bounds(s_havok_multisphere_transform const *transform, float tolerance,
		s_havok_multisphere_bounds *out) const;

	/* Return the largest dot product of direction with a corner of the local bounding box.
	   The direction need not have unit length. */
	virtual float reach(__m128 const &direction) const;

	/* query holds the local start and end points. Supply a full hit record at out with its
	   cutoff fraction set. A nearer entry in [0, 1) replaces the normal, sphere index and
	   fraction and returns true. Tangencies and exits leave the record alone. */
	virtual s_havok_sphere_set_hit cast_ray(void const *query, __m128 *out) const;

	/* Report the nearest entry before the collector cutoff with a world normal and sphere index. */
	virtual void collect_hit(void const *query, s_havok_multisphere_ray_body const *body,
		c_havok_multisphere_hit_collector *collector) const;

	/* Return the sphere count and the byte stride between spheres, with valid cleared. */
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
