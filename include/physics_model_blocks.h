/* Access to the tag blocks of a physics model: the constraints (joints) of six kinds, a walk over all of
   them, and the shapes that the model's tag refers to by type and index. */

#ifndef PHYSICS_MODEL_BLOCKS_H
#define PHYSICS_MODEL_BLOCKS_H

struct s_shape_block_table;

/* Gets the shape that a type and an index name, or null for an unknown type. In the first six blocks the
   shape lies behind the tag's own values, 0x20 to 0x40 bytes into the element. index is not checked. */
void *__fastcall physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index);

#endif
