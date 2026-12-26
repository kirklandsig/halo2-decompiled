/* When a map loads, the game constructs its collision shapes in place in the tag data. */

#ifndef MAP_PHYSICS_SHAPES_H
#define MAP_PHYSICS_SHAPES_H

/* Biped and creature tags use the same layout for their sphere and capsule tables. Collision models,
   physics models and vehicles each have their own shape layout. */
void __fastcall map_construct_physics_shapes();

#endif
