/* A walk over all constraints (joints) of a physics model, which are kept in one tag block for each of six
   kinds (src/physics_model_blocks.cpp). */

#ifndef PHYSICS_CONSTRAINT_ITERATOR_H
#define PHYSICS_CONSTRAINT_ITERATOR_H

#include "base_definitions.h"

/* the place in the walk: physics is the tag data of the physics model, which the caller sets first; type is
   the kind of constraint, 0 to 5, and index the place in the block of that kind */
struct s_physics_constraint_iterator
{
	byte *physics;
	short type;
	short index;
};

/* a tag block of constraints */
struct s_physics_constraint_block
{
	long count;
	byte *elements;
};

void physics_model_constraint_iterator_begin(s_physics_constraint_iterator *iterator);
void physics_model_constraint_iterator_advance(s_physics_constraint_iterator *iterator);
struct s_physics_model_shape_key;
struct s_impact_tag_block;
s_impact_tag_block *physics_model_constraint_block_get(byte *physics_model, s_physics_model_shape_key const *key, long *element_size);

/* gets the constraint that the iterator stands on and the size of an element of its block; NULL at the end of
   the walk */
PRIVATE inline byte *physics_model_constraint_iterator_get_element(s_physics_constraint_iterator *iterator, long *element_size)
{
	s_physics_constraint_block *block = (s_physics_constraint_block *)physics_model_constraint_block_get(iterator->physics,
		(s_physics_model_shape_key const *)&iterator->type, element_size);

	if (iterator->index >= block->count)
		return NULL;
	return block->elements + iterator->index * *element_size;
}

#endif
