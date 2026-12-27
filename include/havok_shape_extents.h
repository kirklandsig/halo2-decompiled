/* Havok estimates a collision shape's reach from the origin and its width limits. The game uses the
   upper width limit to decide how fast a body can move before it needs swept collision tests. */

#ifndef HAVOK_SHAPE_EXTENTS_H
#define HAVOK_SHAPE_EXTENTS_H

#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_query_transform.h"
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
	return kind == _havok_shape_type_collection ||
		(kind > _havok_shape_type_list - 1 && kind <= _havok_shape_type_triangle_collection);
}

/* The dimension query calls only the named methods. The numbered methods reserve
   the unused slots so each call reaches the right entry in the shape's virtual table. */
class c_extent_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long shape_kind() { return 0; }
	virtual void bounds(s_extent_transform const *transform, real tolerance, s_havok_bounds *result) {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void slot10() {}
	virtual long first_key() { return NONE; }
	virtual long next_key(long key) { return NONE; }
	virtual c_extent_shape *child(long key, void *buffer) { return 0; }
	virtual void slot14() {}
	virtual long vertex_count() { return 0; }
};

/* Return the estimated radius and write the smallest and largest width estimates across all children.
   The calculation starts from the identity transform. A list passes each child's radius to the next,
   so the result can be smaller than an earlier child's radius. With no contributions, the limits
   remain FLT_MAX and -FLT_MAX. */
real __stdcall havok_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum);

#endif
