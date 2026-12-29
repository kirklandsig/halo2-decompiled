/* Finding the surface under a point projected onto a collision plane. */

#ifndef COLLISION_BSP2D_H
#define COLLISION_BSP2D_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

#define k_bsp2d_leaf_flag 0x8000
#define k_bsp2d_index_mask 0x7fff

enum e_bsp2d_child
{
	_bsp2d_child_negative = 0,
	_bsp2d_child_positive,
	k_bsp2d_child_count
};

/* A node splits the plane by a line. A child with k_bsp2d_leaf_flag set is a surface index, or NONE. */
struct s_collision_bsp2d_node
{
	union
	{
		point2f normal;
		struct { real normal_x, normal_y; }; /* The sphere walk reads the two coordinates separately. */
	};
	real distance;
	short children[k_bsp2d_child_count];
};

struct s_collision_bsp2d_tree
{
	long count;
	s_collision_bsp2d_node *nodes;
};
CHECK_SIZE(s_collision_bsp2d_node, 0x10);
CHECK_SIZE(s_collision_bsp2d_tree, 8);

/* Returns a candidate surface index or NONE. The planes of a BSP share one array of 2D nodes.
   node_index is the root supplied by the leaf's plane reference (s_bsp_plane_reference in
   collision_bsp_queries.cpp). A point on a dividing line takes the positive child.
   The caller checks the surface outline separately when needed. */
long __fastcall collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long node_index, point2f const *point);

#endif
