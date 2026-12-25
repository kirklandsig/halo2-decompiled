#ifndef COLLISION_BSP_SHAPE_CONSTRUCTION_H
#define COLLISION_BSP_SHAPE_CONSTRUCTION_H

/* For a BSP with surfaces, the 0x70-byte storage holds the collection at 0, wrapper at 0x40, tree at 0x50 and tree code address at 0x68. */
void __fastcall collision_bsp_construct_shapes(long shape_storage, void *block);

#endif
