/* A physics model stores joints in six separate blocks. Damage and body assembly walk them
   in order, skipping empty blocks. */

#ifndef PHYSICS_CONSTRAINT_ITERATOR_H
#define PHYSICS_CONSTRAINT_ITERATOR_H

#include "base_definitions.h"

struct s_physics_model_shape_key;
struct s_impact_tag_block;

/* The caller sets physics to the model tag data before beginning. The adjacent type and index
   form the key for the current joint. */
struct s_physics_constraint_iterator
{
	byte *physics;
	short type;
	short index;
};

/* The iterator reads each joint block as a count and the address of its first element. */
struct s_physics_constraint_block
{
	long count;
	byte *elements;
};

/* Selects the first joint, or leaves the iterator at the end if all blocks are empty. */
void physics_model_constraint_iterator_begin(s_physics_constraint_iterator *iterator);

/* Moves to the next joint, continuing into the next nonempty block. */
void physics_model_constraint_iterator_advance(s_physics_constraint_iterator *iterator);

/* The key type must be 0 through 5 for hinge, limited hinge, ragdoll, spring, ball and socket
   or prismatic. Returns the block and writes its element size in bytes. The index is ignored. */
s_impact_tag_block *physics_model_constraint_block_get(
	byte *physics_model, s_physics_model_shape_key const *key, long *element_size);

/* Returns the current joint and writes its size in bytes. At the end the iterator stays
   on the prismatic block, so this returns NULL and writes the size of a prismatic joint. */
PRIVATE inline byte *physics_model_constraint_iterator_get_element(
	s_physics_constraint_iterator *iterator, long *element_size)
{
	s_physics_constraint_block *block = (s_physics_constraint_block *)physics_model_constraint_block_get(
		iterator->physics, (s_physics_model_shape_key const *)&iterator->type, element_size);

	if (iterator->index >= block->count)
		return NULL;
	return block->elements + iterator->index * *element_size;
}

#endif
