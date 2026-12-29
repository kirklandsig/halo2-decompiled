/* The physics shape that wraps one other shape, its child, and places it by a rotation and a translation. Ray tests
   run in the child's frame. s_physlib_child_transform is the placement alone and c_child_transform the shape. */

#ifndef CHILD_TRANSFORM_H
#define CHILD_TRANSFORM_H

#include "child_transform_sizes.h"
#include "physics_part_tables.h"
#include "counted_reference_objects.h"
#include "physlib_reference.h"
#include "layout_checks.h"

enum
{
	_child_transform_forward = 0,
	_child_transform_left,
	_child_transform_up,
	_child_transform_position,
	k_child_transform_column_count,
	k_child_transform_floats_per_column = 4
};

/* The placement of the child: three axes and a position, each in a four-float column. */
struct s_physlib_child_transform
{
	__m128 columns[k_child_transform_column_count];

	/* Returns one component of a column as a writable float. */
	float &element(int row, int column)
	{
		return ((float *)columns)[column * k_child_transform_floats_per_column + row];
	}

	/* Aligns all three axes with the parent and clears the translation. */
	void load_unit_columns()
	{
		columns[_child_transform_forward] = _mm_setzero_ps();
		columns[_child_transform_left] = _mm_setzero_ps();
		columns[_child_transform_up] = _mm_setzero_ps();
		element(_child_transform_forward, _child_transform_forward) = 1.0f;
		element(_child_transform_left, _child_transform_left) = 1.0f;
		element(_child_transform_up, _child_transform_up) = 1.0f;
		columns[_child_transform_position] = _mm_setzero_ps();
	}
};

/* A transform shape: it wraps one child shape and places it by a rotation and a translation.
   Starts with the child at the parent's origin and aligned with its axes.
   Holds a reference to the child until the transform shape is destroyed.
   Other declarations describe the same layout. Body assembly and sweeps use the one with an s_physlib_pose in
   child_transform_placement.h. Scenery uses the one with a c_query_transform in physlib_bsp_surface_shapes.cpp
   to copy the axes. The factory builds c_physlib_transform_shape from a description. */
class c_child_transform : public c_valued_reference
{
public:
	c_physlib_reference_counted *child;
	s_physlib_child_transform transform;

	c_child_transform(c_physlib_reference_counted *child_shape);
	virtual ~c_child_transform();

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			k_child_transform_block_size, k_child_transform_allocation_tag);
	}

	/* Returns the type descriptor for a transform shape.
	   This query, shape_kind and get_bounds use the implementations in c_physics_transform_shape
	   (physics_part_tables.h), which has the same layout as c_child_transform. */
	virtual void *get_type_descriptor()
	{
		return ((c_physics_transform_shape *)this)->c_physics_transform_shape::get_type_descriptor();
	}

	virtual long shape_kind() const
	{
		return ((c_physics_transform_shape const *)this)->c_physics_transform_shape::shape_kind();
	}

	/* The child writes the minimum and maximum corners of its bounding box to bounds.
	   It uses its own placement followed by matrix and the supplied tolerance. */
	virtual void get_bounds(s_extent_transform const *matrix, float tolerance, __m128 *bounds)
	{
		((c_physics_transform_shape *)this)->c_physics_transform_shape::get_bounds(matrix, tolerance, bounds);
	}

	virtual float reach(__m128 const &direction) const
	{
		return physlib_transform_shape_get_reach(direction);
	}

	virtual c_physlib_child_ray_result cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const
	{
		return physlib_transform_shape_cast_ray(ray, hit);
	}

	virtual void collect_hit(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body,
		void *collector) const
	{
		physlib_transform_shape_collect_hits(ray, body, collector);
	}

	/* Returns how far the shape extends along a unit direction in the parent's frame.
	   This includes the child's offset. */
	float physlib_transform_shape_get_reach(__m128 const &direction) const;

	/* Returns a result with a nonzero value if the ray hits the child.
	   Tests the ray in the child's frame. On a hit, rotates the normal back into the parent frame. */
	c_physlib_child_ray_result physlib_transform_shape_cast_ray(
		s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const;

	/* Passes the ray in child coordinates to the child, which reports its hits to the collector.
	   The collector sees the parent's placement combined with this transform. A shape key identifies
	   a child within its parent shape. The child inherits the transform shape's key. */
	void physlib_transform_shape_collect_hits(
		s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const;
};

CHECK_OFFSET(c_child_transform, child, 0xc);
CHECK_SIZE(c_child_transform, k_child_transform_block_size);

#endif
