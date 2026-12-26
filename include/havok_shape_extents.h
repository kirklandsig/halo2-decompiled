/* Shape measurements use a transform to place nested shapes and a shared test for lists of children. */

#ifndef HAVOK_SHAPE_EXTENTS_H
#define HAVOK_SHAPE_EXTENTS_H

#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include <xmmintrin.h>

enum { k_havok_transform_column_count = 4 };

/* The dimension query carries three rotation columns and a translation down the shape tree. */
struct s_extent_transform
{
	__m128 columns[k_havok_transform_column_count];

	/* Apply the child transform first, then the parent. The result must be separate from the parent. */
	void compose(s_extent_transform const *parent, s_extent_transform const *child);
};

static __forceinline bool shape_kind_is_list(long kind)
{
	return kind == k_havok_collection_kind ||
		(kind > k_havok_list_kind - 1 && kind <= k_havok_triangle_collection_kind);
}

class c_extent_shape;

/* Measure widths from the identity transform and return the estimated radius. A list passes each child's
   radius to the next, so the result can be smaller than an earlier child's radius. */
real __stdcall havok_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum);

#endif
