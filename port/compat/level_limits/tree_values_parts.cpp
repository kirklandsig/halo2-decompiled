// Tests that a view and a sphere still find the same model parts when the level's search
// tree sets any of four values. The walk stores the corner coordinates after the values.
// With room for only one value, a write to another slot changes a corner coordinate.
// @with src/physics_library/shapes/physlib_tree_visibility.cpp src/physics_library/shapes/physlib_tree_leaf_walks.cpp

#include "../../../src/physics_library/shapes/physlib_bounds_tree_volume_queries.cpp"
#include "tree_value_commands.h"

enum { HALF_CELL = (k_physlib_grid_cell_span + 1) / 2 };

static __declspec(align(16)) unsigned char tree[TREE_HEADER_SIZE + 48];
static long leaves[4], ends[4];
static float const reach = 100.0f;

/* Builds one leaf in a box that extends halfway along the chosen axis.
   With NONE, clip the box to a point before setting values so the queries take the whole box. */
static void tree_make(unsigned char const *values, long size, long axis)
{
	unsigned char *next = begin_test_tree(tree, sizeof(tree));

	if (axis == NONE)
	{
		for (long i = 0; i < k_physlib_grid_axis_count; i++)
		{
			*next++ = (unsigned char)(_physlib_tree_command_clip_x_8 + i);
			*next++ = 0;
			*next++ = 0;
		}
	}
	memcpy(next, values, size);
	next += size;
	if (axis != NONE)
	{
		*next++ = (unsigned char)(_physlib_tree_command_clip_x_8 + axis);
		*next++ = 0;
		*next++ = HALF_CELL;
	}
	*next = _physlib_tree_command_leaf_3;
}

/* Returns true if both the view and the sphere find the leaf in the expected list.
   The view ends at the plane x + y + z = 100. The sphere has a radius of 100 and centers on the tree's corner.
   A box partly outside gives a single leaf. A box wholly inside gives that leaf as both its first and its last. */
static bool finds_leaf(unsigned char const *values, long size, long axis)
{
	plane3f plane;
	s_visibility_plane_query view = { 1, &plane };
	__m128 sphere = _mm_set_ps(reach, 0.0f, 0.0f, 0.0f);
	s_physlib_tree_leaf_indices single, whole;
	long const expected = TREE_KEY_BASE + 3;
	bool found = true;

	plane.i = plane.j = plane.k = 1.0f;
	plane.d = -reach;
	single.data = leaves;
	whole.data = ends;
	single.capacity_and_flags = whole.capacity_and_flags = NUMBEROF(leaves) | k_physlib_array_unowned_flag;
	tree_make(values, size, axis);
	for (long i = 0; i < 2; i++)
	{
		single.size = whole.size = 0;
		if (i == 0)
			physlib_tree_collect_in_planes(tree, &view, (s_visibility_query_list *)&single,
				(s_visibility_query_list *)&whole);
		else
			physlib_tree_collect_in_sphere(tree, (s_visibility_sphere_query const *)&sphere,
				(s_visibility_query_list *)&single, (s_visibility_query_list *)&whole);
		if (axis == NONE)
			found = found && single.size == 0 && whole.size == 2 && ends[0] == expected && ends[1] == expected;
		else
			found = found && single.size == 1 && whole.size == 0 && leaves[0] == expected;
	}
	return found;
}

static void port_test(void)
{
	bool bytes = true, words = true, longs = true, inside = true;

	limit_check(finds_leaf(first_value, 0, 0) && finds_leaf(first_value, 0, 1) && finds_leaf(first_value, 0, 2),
		"a view and a sphere find a part");
	limit_check(finds_leaf(first_value, 0, NONE), "and one that is wholly inside");
	limit_check(finds_leaf(first_value, sizeof(first_value), 0) && finds_leaf(first_value, sizeof(first_value), NONE),
		"both queries find the part after commands that set the first value");
	for (long slot = 1; slot < VALUE_SLOTS; slot++)
	{
		/* The commands store the high byte first. Even the smallest value, 255, exceeds the reach of 100.
		   If a value replaces a corner coordinate, the next clip starts the box beyond both queries. */
		unsigned char const one[] = { (unsigned char)(_physlib_tree_command_set_value_8_slot_0 + slot), 0xff };
		unsigned char const two[] = { (unsigned char)(_physlib_tree_command_set_value_16_slot_0 + slot), 0x7f, 0xff };
		unsigned char const four[] = { (unsigned char)(_physlib_tree_command_set_value_32_slot_0 + slot), 0x40, 0, 0,
			0 };

		long const axis = slot - 1;  /* With room for one value, slots 1, 2 and 3 overwrite X, Y and Z respectively. */
		bytes = bytes && finds_leaf(one, sizeof(one), axis);
		words = words && finds_leaf(two, sizeof(two), axis);
		longs = longs && finds_leaf(four, sizeof(four), axis);
		inside = inside && finds_leaf(four, sizeof(four), NONE);
	}
	/* Each width is tested in every slot after the first. The box corner must stay unchanged. */
	limit_check(longs, "a value of four bytes for another leaves the corner of the box alone");
	limit_check(words, "one of two bytes does");
	limit_check(bytes, "and one of a byte");
	limit_check(inside, "after four-byte writes to the other slots, both queries still find the part wholly inside");
}
