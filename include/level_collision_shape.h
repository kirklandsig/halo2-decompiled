/* The physics engine tests level surfaces through a shape collection and its collision tree. */

#ifndef LEVEL_COLLISION_SHAPE_H
#define LEVEL_COLLISION_SHAPE_H

/* Builds the collection, tree and wrapper in the 0x70 bytes at shape_storage, using the tree code
   address already stored at 0x68. Leaves storage alone if the collision BSP in block has no surfaces. */
void __fastcall collision_bsp_construct_shapes(long shape_storage, void *block);

#endif
