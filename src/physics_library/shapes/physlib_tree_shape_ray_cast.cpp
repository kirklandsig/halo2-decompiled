// @flags /O2 /GL-
// A ray cast uses the tree to find candidate keys, then tests the corresponding child shapes.
// Each call builds a fresh cast on the stack.
#include "physlib_tree_shape.h"

// Casts the ray against the tree's children and returns true if a child reports a hit.
// The caller sets the hit fraction in the output for the first test. Each hit replaces the
// output and sets the limit for the tests after it. The output ends with the last hit reported and its
// child key. This is guaranteed to be the closest hit only if each child rejects hits beyond the current limit.
// A sphere ignores the limit, even on the first test.
// @retail 0x2df6e0
s_physlib_tree_cast_answer c_physlib_tree_shape::physlib_tree_shape_cast_ray(void const *ray, void *output)
{
	c_physlib_tree_ray_cast cast;
	return cast.physlib_tree_cast_ray(child, tree, ray, output);
}

// Casts the ray against the tree's children and reports hits to the callback as the cast visits leaves.
// The callback can shorten the remaining search.
// @retail 0x2df720
void c_physlib_tree_shape::physlib_tree_shape_collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback)
{
	c_physlib_tree_ray_cast cast;
	cast.physlib_tree_collect_ray_hits(child, tree, ray, body, callback);
}
