/* One collision shape made of up to eight spheres, for vehicles and physics models: its bounds, its ray
   tests and the layout of its spheres. A ray hit identifies the sphere it entered first. */

#ifndef SPHERE_SET_SHAPE_H
#define SPHERE_SET_SHAPE_H

#include "convex_shape_queries.h"
#include "physlib_shape_type_names.h"
#include "layout_checks.h"

struct c_query_transform;
struct s_physlib_bounds;
struct s_physlib_multisphere_ray_body;
class c_physlib_multisphere_hit_collector;

/* A ray query returns one byte indicating whether it found a nearer hit. */
struct s_physlib_sphere_set_hit
{
	char value;

	s_physlib_sphere_set_hit(bool hit) : value((char)hit) {}
};

/* The model stores each local center with the sphere radius in the fourth lane. */
struct c_sphere_set_shape : c_model_shape
{
	long sphere_count;
	__m128 spheres[k_physlib_multisphere_capacity];

	c_sphere_set_shape() {}
	c_sphere_set_shape(void *owner) : c_model_shape(owner) {}

	/* Return the shared description of the sphere array. */
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_multisphere; }

	/* Enclose all transformed spheres and expand each side by tolerance. */
	virtual void get_bounds(c_query_transform const *transform, float tolerance,
		s_physlib_bounds *out) const;

	/* Return the largest dot product of direction with a corner of the local bounding box.
	   The direction need not have unit length. */
	virtual float reach(__m128 const &direction) const;

	/* Finds where a segment first enters a sphere. query is an s_physlib_segment in the shape's frame.
	   out is a full s_physlib_collection_ray_hit whose fraction is set to the cutoff. An entry at a
	   fraction in [0, 1) below that cutoff replaces its normal, key (the sphere index) and fraction
	   and returns true. Tangencies and exits leave the record alone. */
	virtual s_physlib_sphere_set_hit cast_ray(void const *query, __m128 *out) const;

	/* Hand the collector the nearest entry before its cutoff, with a world normal and the sphere index. */
	virtual void collect_hit(void const *query, s_physlib_multisphere_ray_body const *body,
		c_physlib_multisphere_hit_collector *collector) const;

	/* Describe the sphere array to the convex shape queries: the number of spheres and the byte stride
	   between them, with uses_caller_storage cleared. */
	virtual s_physlib_shape_vertex_layout get_descriptor() const;

	/* Return the address of the first sphere, whatever the index. */
	virtual long *get_vertex_storage(long index);
};

/* A sphere set constructed in place in the tag of a physics model or a vehicle. owner is the tag element it was
   made from. The set belongs to the tag and must not be destroyed on its own: the destructor stops the game. */
struct c_physics_model_sphere_set : c_sphere_set_shape
{
	/* A sphere set in a tag starts with this many references, even when restored.
	   If the count reaches zero, physlib_reference_remove restores it to one for an object in the map cache. */
	enum { k_tag_shape_reference_count = 0x80 };

	c_physics_model_sphere_set() { reference_count = k_tag_shape_reference_count; }
	c_physics_model_sphere_set(void *owner) : c_sphere_set_shape(owner)
	{
		reference_count = k_tag_shape_reference_count;
	}
	virtual ~c_physics_model_sphere_set();
};

CHECK_OFFSET(c_sphere_set_shape, sphere_count, 0xc);
CHECK_OFFSET(c_sphere_set_shape, spheres, 0x10);
CHECK_SIZE(c_physics_model_sphere_set, 0x90);

#endif
