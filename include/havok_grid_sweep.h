/* A box sweep moves a box along a path through a collision grid, a tree of cells stored as a stream of commands,
   and tests the moving shape against the leaves (the shapes at the ends of branches) it reaches. It follows the path of the box center.
   Two classes describe the one object that does this. c_havok_grid_sweep_walker is the view of the setup, where
   the sweep begins with havok_grid_sweep_box. The setup then calls havok_grid_walk_sweep_cells on the same
   object through c_havok_grid_sweep_traversal, the view of the walk through the cells. */

#ifndef HAVOK_GRID_SWEEP_H
#define HAVOK_GRID_SWEEP_H

#include "layout_checks.h"
#include "havok_query_transform.h"
#include <xmmintrin.h>

struct s_havok_sweep_grid;
struct s_havok_mopp_cast_input;
class c_havok_swept_shape_type;
struct s_havok_sweep_grid_holder;

/* Setup reads the shape pointers at the start of each body. Traversal uses s_havok_tree_cast_input
   to read the filter and target body too. The endpoints trace the box center and the half extents
   include padding. */
struct s_havok_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	s_havok_mopp_cast_input const *cast;
	c_havok_swept_shape_type **swept_body;
	s_havok_sweep_grid_holder **tree_body;
};

class c_havok_grid_sweep_walker
{
public:
	char unknown0[0x10];
	s_havok_sweep_grid const *grid;
	float world_units_per_grid_unit; /* One grid unit is one fixed-point step. */
	long swept_shape_type;
	float hit_fraction; /* The collector's limit on the path after the last leaf tested, 1 before any. */
	float last_applied_fraction; /* The limit to which the walk last shortened its path. */
	long collector;
	long start_collector; /* Receives contacts at the start of the path. Zero for none. */
	s_havok_grid_sweep_input const *input;

	void havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector);
};

CHECK_OFFSET(s_havok_grid_sweep_input, cast, 0x30);
CHECK_SIZE(c_havok_grid_sweep_walker, 0x30);

struct s_havok_sweep_vector
{
	__m128 value;

	void operator=(s_havok_sweep_vector const &other)
	{
		value = other.value;
	}
};

// Scale and offset convert positions relative to the grid origin to local coordinates.
// Each branch tracks the box reach along axes and diagonals, the leaf key base and the values stored by commands.
// Three-axis splits start with three times the sum of the unscaled half extents.
// The command values are only stored and copied. The sweep never uses them.
struct s_havok_grid_sweep_state
{
	s_havok_sweep_vector offset;
	s_havok_sweep_vector half_extents;
	float diagonal_reach;
	long precision_bits; /* Each subdivision adds the number of bits in its shift. */
	float scale; /* Current cell units per world unit. */
	long key_base;
#if GAME_BUILD /* A command can name each of four slots. The console has room for the first alone. */
	long values[4];
#else
	long values[1];
#endif
};

struct s_havok_sweep_grid_basis;
struct s_havok_sweep_hit_limit;
struct s_havok_tree_cast_input;

// Walks the cells along the box's path. The filter can reject a leaf before the cast.
// A hit can shorten the remaining path.
class c_havok_grid_sweep_traversal
{
public:
	char unknown0[0x10];
	s_havok_sweep_grid_basis const *grid;
	float world_units_per_grid_unit; /* One grid unit is one fixed-point step. */
	long swept_shape_type;
	float hit_fraction;
	float last_applied_fraction;
	s_havok_sweep_hit_limit *collector;
	long start_collector;
	s_havok_tree_cast_input const *input;

	float world_units_per_fixed_point_unit() const { return world_units_per_grid_unit; }
	/* Walk the cells along the segment and test eligible leaves against the moving shape.
	   The walk clips and rescales the segment in place despite its const declaration.
	   The caller must pass a copy it can discard. */
	void havok_grid_walk_sweep_cells(s_havok_grid_sweep_state *walk, char const *cells, s_havok_segment const *segment);
};

CHECK_SIZE(c_havok_grid_sweep_traversal, 0x30);

#endif
