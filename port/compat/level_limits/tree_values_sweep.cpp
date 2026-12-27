// The search tree of a level's surfaces: a stream of commands that comes with the level. Some of them set one of four
// values, and a walk down the tree has to have room for all. This walk follows a box on its way.

#include "../../../src/havok_grid_sweep_traversal.cpp"
#include "tree_values.h"

/* Every surface is left out before the box is held against it. */
class c_test_filter : public c_havok_sweep_leaf_filter
{
public:
	virtual s_havok_sweep_filter_result accepts(s_havok_grid_cast_input *, void const *, s_havok_sweep_target_body const *,
		c_havok_sweep_collection *, long key)
	{
		s_havok_sweep_filter_result result;
		if (leaf_count < (long)NUMBEROF(leaves))
			leaves[leaf_count++] = key;
		result.value = false;
		return result;
	}
};

/* From one corner of the tree to the other. */
static void walk_along_sweep(void)
{
	static c_havok_grid_sweep_traversal sweep;
	static c_test_filter filter;
	static s_havok_grid_cast_input dispatch;
	static s_havok_tree_cast_input input;
	static long body[8], holder[8];
	static s_havok_grid_sweep_state start;
	s_havok_segment segment = { _mm_set_ps1(0.0f), _mm_set_ps1(255.0f) };

	dispatch.filter = &filter;
	input.cast = &dispatch;
	body[0] = (long)holder;
	input.tree_body = (s_havok_sweep_target_body const *)body;
	sweep.input = &input;
	sweep.hit_fraction = sweep.last_applied_fraction = 1.0f;
	start.scale = 1.0f;
	sweep.havok_grid_walk_sweep_cells(&start, (char const *)tree + 0x30, &segment);
}

static void port_test(void)
{
	check_walk(walk_along_sweep, ROOM_OF(s_havok_grid_sweep_state));
}
