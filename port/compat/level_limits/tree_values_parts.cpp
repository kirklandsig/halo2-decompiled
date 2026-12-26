// The search tree of a model's parts: a stream of commands that comes with the level. Some of them set one of four
// values, and a walk down the tree has to have room for all. These walks look for the parts that a view or a sphere
// touches. The corner of the current box stands behind the values, so without room for them the parts there are lost.
// @with src/havok_tree_visibility.cpp src/havok_convex_search_initialization.cpp

#include "../../../src/havok_bounds_tree_volume_queries.cpp"
#include "../network_limits/limits.h"

/* The head of a tree has 48 bytes, with the origin and the units of a length first. */
static __declspec(align(16)) unsigned char tree[0x30 + 48];
static long leaves[4], ends[4];
static float const reach = 100.0f;

/* The first command adds 10 to the number of the leaf, and the last is leaf 3. Between them are the values and a box from
   the corner of the tree to its middle along one axis, or a box without a size in the corner and then the values. */
static void tree_make(unsigned char const *values, long size, long axis)
{
	unsigned char *next = tree + 0x30;

	memset(tree, 0, sizeof(tree));
	((float *)tree)[3] = 1.0f;
	*next++ = _havok_tree_command_add_offset_one_byte;
	*next++ = 10;
	if (axis == NONE)
	{
		for (long i = 0; i < 3; i++)
		{
			*next = (unsigned char)(_havok_tree_command_bounds_x + i);
			next += 3;
		}
	}
	memcpy(next, values, size);
	next += size;
	if (axis != NONE)
	{
		*next++ = (unsigned char)(_havok_tree_command_bounds_x + axis);
		*next++ = 0;
		*next++ = 0x80;
	}
	*next = k_havok_tree_inline_leaf_base + 3;
}

/* Tells whether a view and a sphere, which end 100 units from the corner of the tree, both find the leaf: by itself when
   its box lies partly outside, else as the first and the last leaf of a box that lies inside. */
static bool finds_leaf(unsigned char const *values, long size, long axis)
{
	plane3f plane;
	s_visibility_plane_query view = { 1, &plane };
	__m128 sphere = _mm_set_ps(reach, 0.0f, 0.0f, 0.0f);
	s_havok_tree_leaf_offsets single, whole;
	bool found = true;

	plane.i = plane.j = plane.k = 1.0f;
	plane.d = -reach;
	single.data = leaves;
	whole.data = ends;
	single.capacity_and_flags = whole.capacity_and_flags = NUMBEROF(leaves) | k_havok_array_unowned_flag;
	tree_make(values, size, axis);
	for (long i = 0; i < 2; i++)
	{
		single.size = whole.size = 0;
		if (i == 0)
			havok_tree_collect_in_planes(tree, &view, (s_visibility_query_list *)&single,
				(s_visibility_query_list *)&whole);
		else
			havok_tree_collect_in_sphere(tree, (s_visibility_sphere_query const *)&sphere,
				(s_visibility_query_list *)&single, (s_visibility_query_list *)&whole);
		if (axis == NONE)
			found = found && single.size == 0 && whole.size == 2 && ends[0] == 13 && ends[1] == 13;
		else
			found = found && single.size == 1 && whole.size == 0 && leaves[0] == 13;
	}
	return found;
}

static void port_test(void)
{
	static unsigned char const first[] = { 0x60, 1, 0x64, 1, 2, 0x68, 1, 2, 3, 4 };
	bool bytes = true, words = true, longs = true, inside = true;

	limit_check(finds_leaf(first, 0, 0) && finds_leaf(first, 0, 1) && finds_leaf(first, 0, 2),
		"a view and a sphere find a part");
	limit_check(finds_leaf(first, 0, NONE), "and one that is wholly inside");
	limit_check(finds_leaf(first, sizeof(first), 0) && finds_leaf(first, sizeof(first), NONE),
		"also behind commands that set the first value");
	for (long slot = 1; slot < 4; slot++)
	{
		unsigned char one[] = { 0x60, 0xff }, two[] = { 0x64, 0x7f, 0xff }, four[] = { 0x68, 0x40, 0, 0, 0 };

		one[0] += (unsigned char)slot;
		two[0] += (unsigned char)slot;
		four[0] += (unsigned char)slot;
		bytes = bytes && finds_leaf(one, sizeof(one), slot - 1);
		words = words && finds_leaf(two, sizeof(two), slot - 1);
		longs = longs && finds_leaf(four, sizeof(four), slot - 1);
		inside = inside && finds_leaf(four, sizeof(four), NONE);
	}
	limit_check(longs, "a value of four bytes for another leaves the corner of the box alone");
	limit_check(words, "one of two bytes does");
	limit_check(bytes, "and one of a byte");
	limit_check(inside, "and the part that is wholly inside is found behind them");
}
