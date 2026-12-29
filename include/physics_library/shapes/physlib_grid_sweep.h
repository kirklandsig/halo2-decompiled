/* A box sweep moves a box along a path through a collision grid, a tree of cells stored as a stream of commands,
   and tests the moving shape against the leaves (the shapes at the ends of branches) it reaches. It follows the path of the box center.
   Two classes describe the one object that does this. c_physlib_grid_sweep_walker is the view of the setup, where
   the sweep begins with physlib_grid_sweep_box. The setup then calls physlib_grid_walk_sweep_cells on the same
   object through c_physlib_grid_sweep_traversal, the view of the walk through the cells. */

#ifndef PHYSLIB_GRID_SWEEP_H
#define PHYSLIB_GRID_SWEEP_H

#include "layout_checks.h"
#include "physlib_query_transform.h"
#include "physlib_tree_commands.h"
#include <xmmintrin.h>

struct s_physlib_sweep_grid;
struct s_physlib_mopp_cast_input;
class c_physlib_swept_shape_type;
struct s_physlib_sweep_grid_holder;

/* Describes one sweep: the path, the size of the box, the cast settings and the two bodies.
   The endpoints trace the box center and the half extents include padding.
   Give both endpoints and the half extents in the tree body's frame, in world units.
   Setup reads the shape pointers at the start of each body. Traversal uses s_physlib_tree_cast_input
   to read the filter and target body too. */
struct s_physlib_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	s_physlib_mopp_cast_input const *cast;
	c_physlib_swept_shape_type **swept_body;
	s_physlib_sweep_grid_holder **tree_body;
};

class c_physlib_grid_sweep_walker
{
public:
	char unknown0[0x10];
	s_physlib_sweep_grid const *grid;
	float world_units_per_grid_unit; /* One grid unit is one fixed-point step. */
	long swept_shape_type;
	float hit_fraction; /* The collector's limit on the path after the last leaf tested, 1 before any. */
	float last_applied_fraction; /* The limit to which the walk last shortened its path. */
	long collector;
	long start_collector; /* Receives contacts at the start of the path. Zero for none. */
	s_physlib_grid_sweep_input const *input;

	void physlib_grid_sweep_box(s_physlib_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector);
};

CHECK_OFFSET(s_physlib_grid_sweep_input, cast, 0x30);
CHECK_SIZE(c_physlib_grid_sweep_walker, 0x30);

struct s_physlib_sweep_vector
{
	__m128 value;

	void operator=(s_physlib_sweep_vector const &other)
	{
		value = other.value;
	}
};

// Holds the state of the walk in one branch of the tree.
// Scale and offset convert positions relative to the grid origin to local coordinates.
// Each branch tracks the box reach along axes and diagonals, the leaf key base and the values stored by commands.
// diagonal_reach serves only the splits on a sum or difference of all three coordinates.
// It starts as three times the sum of the unscaled half extents.
// The command values are only stored and copied. The sweep never uses them.
struct s_physlib_grid_sweep_state
{
	s_physlib_sweep_vector offset;
	s_physlib_sweep_vector half_extents;
	float diagonal_reach;
	long precision_bits; /* Each rescale command adds its shift count, 1 to 4. The sweep only carries the sum. */
	float scale; /* Current cell units per world unit. */
	long key_base;
	long values[PHYSLIB_TREE_VALUE_SLOTS];
};

struct s_physlib_sweep_grid_basis;
struct s_physlib_sweep_hit_limit;
struct s_physlib_tree_cast_input;

// Walks the cells along the box's path. The filter can reject a leaf before the cast.
// A hit can shorten the remaining path.
class c_physlib_grid_sweep_traversal
{
public:
	char unknown0[0x10];
	s_physlib_sweep_grid_basis const *grid;
	float world_units_per_grid_unit; /* One grid unit is one fixed-point step. */
	long swept_shape_type;
	float hit_fraction;
	float last_applied_fraction;
	s_physlib_sweep_hit_limit *collector;
	long start_collector;
	s_physlib_tree_cast_input const *input;

	float world_units_per_fixed_point_unit() const { return world_units_per_grid_unit; }
	/* Walk the cells along the segment and test eligible leaves against the moving shape.
	   The walk clips and rescales the segment in place despite its const declaration.
	   The caller must pass a copy it can discard. */
	void physlib_grid_walk_sweep_cells(s_physlib_grid_sweep_state *walk, char const *cells,
		s_physlib_segment const *segment);
};

CHECK_SIZE(c_physlib_grid_sweep_traversal, 0x30);

#endif
