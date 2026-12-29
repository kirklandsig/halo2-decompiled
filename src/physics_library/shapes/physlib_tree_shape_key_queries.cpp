// @flags /O2 /GL-
// These queries append candidate child keys from tree cells that overlap a sphere or box.
// In a level tree, a key can identify a whole geometry instance.
// Each query keeps its search state on the stack.
// The key array needs a capacity word after the count.
#include "physlib_tree_shape_key_queries.h"
#include "physlib_query_transform.h"

// The three views below use aligned storage for the query fields to match the original's code.
// Each #define gives the view the name of its class in physlib_surface_tree_queries.cpp.
#define c_physlib_tree_sphere_query_storage c_physlib_tree_sphere_query
class c_physlib_tree_sphere_query_storage
{
public:
	__m128 storage[2];

	void physlib_tree_query_sphere(void const *tree, const __m128 *sphere, s_surface_key_array *keys);
};
#undef c_physlib_tree_sphere_query_storage

// This view of c_physlib_tree_box_query is aligned storage in the same way.
#define c_physlib_tree_box_query_storage c_physlib_tree_box_query
class c_physlib_tree_box_query_storage
{
public:
	__m128 storage[4];

	void physlib_tree_query_transformed_box(void const *tree, const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys);
};
#undef c_physlib_tree_box_query_storage

// This view of c_physlib_tree_bounds_query is aligned storage in the same way.
#define c_physlib_tree_bounds_query_storage c_physlib_tree_bounds_query
class c_physlib_tree_bounds_query_storage
{
public:
	__m128 storage[4];

	void physlib_tree_query_bounds(void const *tree, const s_query_bounds *bounds, s_surface_key_array *keys);
};
#undef c_physlib_tree_bounds_query_storage

// Appends the keys of children that may touch a sphere. The first three components give the
// sphere's center and the fourth gives its radius.
// @retail 0x2df5e0
void c_physlib_tree_shape_query_view::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	c_physlib_tree_sphere_query query;
	query.physlib_tree_query_sphere(tree, sphere, keys);
}

// Appends the keys of children that may touch a box. The matrix takes the box to tree coordinates.
// The search uses its axis-aligned bounds there, expanded on each side by the tolerance.
// @retail 0x2df610
void c_physlib_tree_shape_query_view::query_box(const c_query_transform *matrix, const __m128 *half_extents, float tolerance, s_surface_key_array *keys)
{
	c_physlib_tree_box_query query;
	query.physlib_tree_query_transformed_box(tree, matrix, half_extents, tolerance, keys);
}

// Appends the keys of children that may touch an axis-aligned box in tree coordinates.
// The search converts the two corners directly to the tree's fixed-point grid.
// @retail 0x2df640
void c_physlib_tree_shape_query_view::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	c_physlib_tree_bounds_query query;
	query.physlib_tree_query_bounds(tree, bounds, keys);
}
