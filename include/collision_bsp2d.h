#ifndef COLLISION_BSP2D_H
#define COLLISION_BSP2D_H

struct s_collision_bsp2d_tree;
struct point2f;

/* Returns the surface that holds a point projected onto the tree's plane, or -1. */
long __fastcall collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long index, point2f const *point);

#endif
