// Tests that box and sphere searches find the same surfaces when the level's search tree sets any of four values.
// The level supplies the tree as a stream of commands. Each search needs room for all four values.

#include "../../../src/physics_library/shapes/physlib_surface_tree_queries.cpp"
#include "tree_values.h"

static void list_make(s_physlib_surface_key_list *list)
{
	list->data = leaves;
	list->size = 0;
	list->capacity_and_flags = NUMBEROF(leaves) | k_physlib_array_unowned_flag;
}

/* The box covers the whole tree, which has 2 to the 24th units along each side.
   The sphere sits at the center and reaches the middle of each face. */
static void walk_in_box(void)
{
	static c_physlib_tree_bounds_query query;
	s_query_bounds bounds = { _mm_set_ps1(0.0f), _mm_set_ps1(MAX_TREE_COORDINATE) };
	s_physlib_surface_key_list list;

	list_make(&list);
	query.physlib_tree_query_bounds(tree, &bounds, (s_surface_key_array *)&list);
	leaf_count = list.size;
}
static void walk_in_sphere(void)
{
	static c_physlib_tree_sphere_query query;
	__m128 sphere = _mm_set_ps1((MAX_TREE_COORDINATE + 1) / 2);
	s_physlib_surface_key_list list;

	list_make(&list);
	query.physlib_tree_query_sphere(tree, &sphere, (s_surface_key_array *)&list);
	leaf_count = list.size;
}

static void port_test(void)
{
	check_walk(walk_in_box, ROOM_OF(s_physlib_cell_range));
	check_walk(walk_in_sphere, ROOM_OF(s_physlib_sphere_walk));
}
