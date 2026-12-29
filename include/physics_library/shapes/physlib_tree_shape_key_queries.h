/* Three queries search a tree shape for children near a sphere, a transformed box or an axis-aligned box. */

#ifndef PHYSLIB_TREE_SHAPE_KEY_QUERIES_H
#define PHYSLIB_TREE_SHAPE_KEY_QUERIES_H

#include <xmmintrin.h>

struct c_query_transform;

/* The start of the caller's growable array, to which the queries append child keys. The caller's own type
   has a capacity word right after count. The search reads it through s_physlib_surface_key_list to grow the array. */
struct s_surface_key_array
{
	unsigned long *keys;
	long count;
};

/* The lower and the upper corner of an axis-aligned box. */
struct s_query_bounds
{
	__m128 minimum, maximum;
};

/* The searches of a tree shape for nearby candidates. A key usually identifies a child in the collection.
   In the breakable surface tree it indexes a surface bounds record. Each query appends candidates to keys.
   The first three components of sphere give its center and the fourth gives its
   radius. In query_box, matrix places the box in the tree's frame. The search expands its axis-aligned
   bounds by tolerance on each side. query_bounds takes a box in tree coordinates.
   This view of c_physlib_tree_shape names only the tree. Ray casts use the same pointer at offset 0x10. */
struct c_physlib_tree_shape_query_view
{
	char shape_header_and_child[0x10];
	void const *tree;

	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

#endif
