/* The physics library estimates a collision shape's reach from the origin and its width limits. The game uses the upper
   width limit to decide how fast a body can move before it needs swept collision tests. */

#ifndef PHYSLIB_SHAPE_EXTENTS_H
#define PHYSLIB_SHAPE_EXTENTS_H

#include "base_definitions.h"
#include "physlib_shape_type_names.h"
#include "physlib_query_transform.h"
#include <xmmintrin.h>

enum { k_physlib_transform_column_count = 4 };

/* The dimension query carries three rotation columns and a translation down the shape tree. */
struct s_extent_transform
{
	__m128 columns[k_physlib_transform_column_count];

	/* Apply the child transform first, then the parent. The result must be separate from the parent. */
	void compose(s_extent_transform const *parent, s_extent_transform const *child);
};

/* True for shapes whose children the query visits by key, from first_key to NONE. */
static __forceinline bool shape_kind_has_collection_keys(long kind)
{
	return kind == _physlib_shape_type_collection ||
		(kind > _physlib_shape_type_list - 1 && kind <= _physlib_shape_type_triangle_collection);
}

/* The first ten methods belong to all shapes. Collections use slots 10 through 14 for child queries.
   Triangles supply vertex_count at slot 15. The unused entries omit the original signatures. */
class c_extent_shape
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
	virtual void bounds(s_extent_transform const *transform, real tolerance, s_physlib_bounds *result) {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_hit_slot() {}
	virtual void unused_child_count_slot() {}
	virtual long first_key() { return NONE; }
	virtual long next_key(long key) { return NONE; }
	virtual c_extent_shape *child(long key, void *buffer) { return 0; }
	virtual void unused_get_child_collision_filter_slot() {}
	virtual long vertex_count() { return 0; }
};

/* Return the estimated radius and write the smallest and largest width estimates across all children.
   The calculation starts from the identity transform. A list passes each child's radius to the next.
   Most primitives replace it with their own estimate, so the result can be smaller than an earlier
   child's radius. With no contributions, the limits remain FLT_MAX and -FLT_MAX. */
real __stdcall physlib_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum);

#endif
