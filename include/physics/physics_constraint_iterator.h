/* A walk over the joints of a physics model, which stores them in six blocks, one array for each kind of joint.
   A joint and a constraint are the same thing: the function names here call a joint a constraint. Damage and the
   code that builds an object's constraints (physlib_component_constraints.cpp) walk the joints in order, skipping
   empty blocks. Start at physics_model_constraint_iterator_begin. */

#ifndef PHYSICS_CONSTRAINT_ITERATOR_H
#define PHYSICS_CONSTRAINT_ITERATOR_H

#include "base_definitions.h"
#include "impacts.h"
#include "layout_checks.h"

/* A walk over all joints of a physics model. The caller sets physics to the model's tag data before
   beginning. */
struct s_physics_constraint_iterator
{
	byte *physics; /* an s_physics_model_tag */
	s_physics_model_element_key joint_key; /* the kind of the current joint and its index in the block of that kind */
};
CHECK_OFFSET(s_physics_constraint_iterator, joint_key, 4);
CHECK_SIZE(s_physics_constraint_iterator, 8);

/* Selects the first joint, or leaves the iterator at the end if all blocks are empty. */
void physics_model_constraint_iterator_begin(s_physics_constraint_iterator *iterator);

/* Moves to the next joint, continuing into the next nonempty block. */
void physics_model_constraint_iterator_advance(s_physics_constraint_iterator *iterator);

/* Returns the block that holds the model's joints of one kind and writes its element size in bytes.
   The type of the key must be an e_physics_joint_kind (physlib_components.h). Its index is ignored.
   The tag calls a slider, which moves along one axis, a prismatic joint. */
s_physics_model_block *physics_model_constraint_block_get(
	byte *physics_model, s_physics_model_element_key const *key, long *element_size);

/* Returns the current joint and writes its size in bytes. At the end the iterator stays
   on the block of sliders, so this returns NULL and writes the size of a slider. */
PRIVATE inline byte *physics_model_constraint_iterator_get_element(
	s_physics_constraint_iterator *iterator, long *element_size)
{
	s_physics_model_block *block = physics_model_constraint_block_get(
		iterator->physics, &iterator->joint_key, element_size);

	if (iterator->joint_key.index >= block->count)
		return NULL;
	return block->address + iterator->joint_key.index * *element_size;
}

#endif
