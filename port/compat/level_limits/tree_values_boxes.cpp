// The search tree of a level's surfaces: a stream of commands that comes with the level. Some of them set one of four
// values, and a walk down the tree has to have room for all. These walks look for the surfaces in a box and in a sphere.

#include "../../../src/havok_surface_tree_queries.cpp"
#include "tree_values.h"

static void list_make(s_havok_surface_key_list *list)
{
	list->data = leaves;
	list->size = 0;
	list->capacity_and_flags = NUMBEROF(leaves) | k_havok_array_unowned_flag;
}

/* The box covers the whole tree, which has 2 to the 24th units along each side.
   The sphere sits at the center and reaches the middle of each face. */
static void walk_in_box(void)
{
	static c_havok_tree_bounds_query query;
	s_query_bounds bounds = { _mm_set_ps1(0.0f), _mm_set_ps1(MAX_TREE_COORDINATE) };
	s_havok_surface_key_list list;

	list_make(&list);
	query.havok_tree_query_bounds(tree, &bounds, (s_surface_key_array *)&list);
	leaf_count = list.size;
}
static void walk_in_sphere(void)
{
	static c_havok_tree_sphere_query query;
	__m128 sphere = _mm_set_ps1((MAX_TREE_COORDINATE + 1) / 2);
	s_havok_surface_key_list list;

	list_make(&list);
	query.havok_tree_query_sphere(tree, &sphere, (s_surface_key_array *)&list);
	leaf_count = list.size;
}

static void port_test(void)
{
	check_walk(walk_in_box, ROOM_OF(s_havok_cell_range));
	check_walk(walk_in_sphere, ROOM_OF(s_havok_sphere_walk));
}
