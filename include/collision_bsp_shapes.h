/* Turns the surfaces, edges and vertices of a collision BSP that a sphere touches into the prisms,
   cylinders and spheres of a shape collection, against which points and lines are then tested. */

#ifndef COLLISION_BSP_SHAPES_H
#define COLLISION_BSP_SHAPES_H

#include "base_definitions.h"

struct s_bsp_sphere_hits;
struct s_collision_bsp_geometry;
struct transform4x3f;
struct s_collision_shape_collection;

/* Expands the sphere hits so the game can test just the center of an upright capsule's lower end. height
   separates the end centers and thickness is the radius. A NULL matrix means world space.
   For level geometry object_index and the packed BSP key are both NONE. */
void __fastcall collision_bsp_expand_sphere_hits(
	s_bsp_sphere_hits const *hits, s_collision_bsp_geometry const *source,
	transform4x3f const *matrix, real height, real thickness, long object_index, long bsp_position,
	s_collision_shape_collection *collection);

#endif
