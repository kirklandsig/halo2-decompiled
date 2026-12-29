/* A shape collection uses keys to find children for bounds, reach and ray queries. The key -1 marks
   the end of the collection. */

#ifndef PHYSLIB_SHAPE_COLLECTION_H
#define PHYSLIB_SHAPE_COLLECTION_H

#include "collision_instance_markers.h"
#include "physlib_shape_type_names.h"
#include <xmmintrin.h>
#include "layout_checks.h"

/* The collection combines its children's axis-aligned boxes in the requested frame. */
struct s_physlib_shape_collection_bounds
{
	union
	{
		__m128 lower;
		__m128 minimum;
	};
	union
	{
		__m128 upper;
		__m128 maximum;
	};
};

struct s_physlib_collection_ray_input;
/* A ray body holds the shape, its key, its placement and a link to its parent.
   The links identify the path to a hit. physlib_shape_collection_queries.cpp defines the record. */
struct s_physlib_collection_ray_body;
/* The hit records the surface normal, the child key and the fraction of the way along the ray from start to end.
   All children of a collection share one record. Boxes, hulls and triangles test against the fraction already
   in it, but a single sphere or capsule overwrites it. The collection replaces the child's key with its own
   key for that child. */
struct s_physlib_collection_ray_hit
{
	__m128 normal;
	long key;
	float fraction;
};
CHECK_OFFSET(s_physlib_collection_ray_hit, key, 0x10);
CHECK_OFFSET(s_physlib_collection_ray_hit, fraction, 0x14);
class c_physlib_collection_child_shape;

/* A ray test or filter returns a nonzero byte on success. */
class c_physlib_ray_test_result
{
public:
	c_physlib_ray_test_result() {}
	char value;
};

typedef s_physlib_collection_ray_input s_physlib_shape_ray_input;

/* The collection asks each child for bounds, reach along a direction or a single ray hit.
   The first six slots are placeholders for the methods that come first in every shape. */
class c_physlib_shape_ray_query
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_copy_name_slot() = 0;
	virtual void unused_set_name_slot() = 0;
	virtual void unused_get_type_descriptor_slot() = 0;
	virtual void unused_add_referenced_object_slot() = 0;
	virtual void unused_shape_kind_slot() = 0;
	virtual void bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const = 0;
	void box_around(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
	{
		bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const = 0;
	virtual c_physlib_ray_test_result cast_ray(s_physlib_shape_ray_input const *ray,
		s_physlib_collection_ray_hit *hit) const = 0;
};

/* A child can also report hits directly to the caller's collector. */
class c_physlib_collection_child_shape : public c_physlib_shape_ray_query
{
public:
	using c_physlib_shape_ray_query::cast_ray;
	virtual void cast_ray(s_physlib_collection_ray_input const *ray, s_physlib_collection_ray_body const *body,
		void *collector) const = 0;
};

/* Collections supply child keys and shapes. These queries walk the keys until NONE. */
class c_physlib_shape_collection : public c_physlib_shape_collection_base
{
public:
	virtual long shape_kind() const { return _physlib_shape_type_collection; }

	/* Merge the transformed child boxes with the given tolerance. An empty collection has both corners at zero. */
	virtual void get_bounds(__m128 const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;

	/* Return the greatest child projection, or -FLT_MAX for an empty collection. */
	virtual float physlib_collection_get_maximum_projection(__m128 const *direction) const;

	/* Return true if any accepted child hits. Continue after a hit and save the key of the last child that
	   reports one. A single sphere or capsule ignores the hits before it, so the last need not be the closest. */
	virtual c_physlib_ray_test_result physlib_collection_cast_ray(s_physlib_shape_ray_input const *ray,
		s_physlib_collection_ray_hit *hit) const;

	/* Pass every accepted child the same collector and link its body back to the parent. */
	virtual void physlib_collection_collect_ray_hits(s_physlib_collection_ray_input const *ray,
		s_physlib_collection_ray_body const *body, void *collector) const;

	/* Count keys by iteration. The keys need not be consecutive. */
	virtual long child_count();
	virtual long first_key() const = 0;
	virtual dword next_key(dword key) const = 0;

	/* Return an existing child or build a temporary one in storage. Collection queries reuse the same
	   256-byte buffer, aligned to 16 bytes, for successive children. */
	virtual void const *make_shape(dword key, void *storage) const = 0;

	/* Return the child's collision filter key. The base collection supplies zero for every child. */
	virtual long get_child_collision_filter(long key) const { return 0; }

	c_physlib_collection_child_shape const *part(long key, char *buffer) const
	{
		return static_cast<c_physlib_collection_child_shape const *>(make_shape(key, buffer));
	}
	long first() const { return first_key(); }
	long next(long key) const { return next_key(key); }
};

/* The ray filter decides which child keys to test. */
class c_physlib_collection_ray_filter
{
public:
	virtual c_physlib_ray_test_result accepts(s_physlib_collection_ray_input const *ray,
		c_physlib_shape_collection const *container, long key) const = 0;
};

/* The ray of a collection query: two endpoints in the shape's frame, a collision filter key and an
   optional filter. physlib_bounded_ray_cast.cpp transforms the endpoints into that frame.
   The filter decides which children to test. Without a filter, the ray tests every child. */
struct s_physlib_collection_ray_input
{
	__m128 from;
	__m128 to;
	long collision_filter;
	c_physlib_collection_ray_filter *filter;
};

#endif
