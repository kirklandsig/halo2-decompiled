// Tests that a moving box reaches the same surfaces when the level's search tree
// sets any of the four values that the walk carries down a branch.
// The sweep never uses them.

#include "../../../src/physics_library/shapes/physlib_grid_sweep_traversal.cpp"
#include "tree_values.h"

/* Record each surface the sweep reaches, then reject it before collision testing. */
class c_test_filter : public c_physlib_sweep_leaf_filter
{
public:
	virtual s_physlib_sweep_filter_result accepts(s_physlib_grid_cast_input *, void const *, s_physlib_sweep_target_body const *,
		c_physlib_sweep_collection *, long key)
	{
		s_physlib_sweep_filter_result result;
		record_leaf(key);
		result.value = false;
		return result;
	}
};

/* Sweeps a box between opposite corners of the tree and records the surface keys it visits.
   The box has zero width along each axis, so it follows the line between the corners. */
static void walk_along_sweep(void)
{
	static c_physlib_grid_sweep_traversal sweep;
	static c_test_filter filter;
	static s_physlib_grid_cast_input dispatch;
	static s_physlib_tree_cast_input input;
	static s_physlib_sweep_target_body body;
	static s_physlib_sweep_tree_shape shape;
	static s_physlib_grid_sweep_state start;
	s_physlib_segment segment = { _mm_set_ps1(0.0f), _mm_set_ps1(k_physlib_grid_cell_span) };

	dispatch.filter = &filter;
	input.cast = &dispatch;
	body.shape = &shape;
	input.tree_body = &body;
	sweep.input = &input;
	sweep.hit_fraction = sweep.last_applied_fraction = 1.0f;
	start.scale = 1.0f;
	sweep.physlib_grid_walk_sweep_cells(&start, (char const *)tree + TREE_HEADER_SIZE, &segment);
}

static void port_test(void)
{
	check_walk(walk_along_sweep, ROOM_OF(s_physlib_grid_sweep_state));
}
