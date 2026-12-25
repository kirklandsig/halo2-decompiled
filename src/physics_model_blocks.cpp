// @flags /O2 /Ob1 /Gr
/* Access to the tag blocks of a physics model: the constraints (joints) of six kinds, a walk over all of
   them, and the shapes that the model's tag refers to by type and index. */

#include "base_definitions.h"
#include "impacts.h"
#include "physics_model_blocks.h"

// Gets the tag block of the constraints of one kind and the size of its elements. key->type is the kind: 0
// hinge, 1 limited hinge, 2 ragdoll joint, 3 spring, 4 ball and socket, 5 prismatic joint.
// @retail 0x1eb1b0
s_impact_tag_block *physics_model_constraint_block_get(
	byte *physics_model,
	s_physics_model_shape_key const *key,
	long *element_size)
{
	s_impact_tag_block *block;

	switch (key->type)
	{
	case 0:
		block = (s_impact_tag_block *)(physics_model + 0xb0);
		*element_size = 0x78;
		break;
	case 1:
		block = (s_impact_tag_block *)(physics_model + 0xe8);
		*element_size = 0x84;
		break;
	case 2:
		block = (s_impact_tag_block *)(physics_model + 0xb8);
		*element_size = 0x94;
		break;
	case 3:
		block = (s_impact_tag_block *)(physics_model + 0xf8);
		*element_size = 0x7c;
		break;
	case 4:
		block = (s_impact_tag_block *)(physics_model + 0xf0);
		*element_size = 0x78;
		break;
	case 5:
		block = (s_impact_tag_block *)(physics_model + 0x100);
		*element_size = 0x84;
		break;
	default:
		__assume(0);
	}
	return block;
}

/* the place in a walk over the constraints (physics_constraint_iterator.h) */
struct s_physics_constraint_iterator
{
	byte *physics;
	short type;
	short index;
};

// Moves the iterator to the first constraint, past empty blocks. The volatile local here and in
// physics_model_constraint_iterator_advance matches the original's code.
// @retail 0x1eb110
void physics_model_constraint_iterator_begin(s_physics_constraint_iterator *iterator)
{
	byte *volatile element;
	iterator->type = 0;
	iterator->index = 0;
	s_physics_model_shape_key *key = (s_physics_model_shape_key *)&iterator->type;
	for (;;)
	{
		long size;
		s_impact_tag_block *block = physics_model_constraint_block_get(iterator->physics, key, &size);
		if (key->index < block->count)
		{
			byte *value = block->address + key->index * size;
			element = value;
			if (value)
				break;
		}
		if (key->type >= 5)
			break;
		key->type++;
		iterator->index = 0;
	}
}

// Moves the iterator to the next constraint, in the next block that has one when its own block ends.
// @retail 0x1eb160
void physics_model_constraint_iterator_advance(s_physics_constraint_iterator *iterator)
{
	byte *volatile element;
	iterator->index++;
	s_physics_model_shape_key *key = (s_physics_model_shape_key *)&iterator->type;
	for (;;)
	{
		long size;
		s_impact_tag_block *block = physics_model_constraint_block_get(iterator->physics, key, &size);
		if (key->index < block->count)
		{
			byte *value = block->address + key->index * size;
			element = value;
			if (value)
				break;
		}
		if (key->type >= 5)
			break;
		key->type++;
		iterator->index = 0;
	}
}

/* the blocks of a physics model's tag that hold shapes */
struct s_shape_block_table
{
	byte field_0[0x48];
	s_impact_tag_block shapes[6];
	byte field_78[0x90 - 0x78];
	s_impact_tag_block shape_lists;
	byte field_98[8];
	s_impact_tag_block shape_trees;
	byte field_a8[0x108 - 0xa8];
	s_impact_tag_block phantom_shapes;
};

// Gets the shape that a type and an index name, or null for an unknown type. In the first six blocks the
// shape lies behind the tag's own values, 0x20 to 0x40 bytes into the element. index is not checked.
// @retail 0x1eaf30
void *physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index)
{
	void *result = NULL;
	switch (type)
	{
	case 0: result = (byte *)table->shapes[0].address + index * 0x80 + 0x30; break;
	case 5: result = (byte *)table->shapes[1].address + index * 0xb0 + 0x20; break;
	case 1: result = (byte *)table->shapes[2].address + index * 0x50 + 0x20; break;
	case 2: result = (byte *)table->shapes[3].address + index * 0x90 + 0x40; break;
	case 3: result = (byte *)table->shapes[4].address + index * 0x60 + 0x20; break;
	case 4: result = (byte *)table->shapes[5].address + index * 0x100 + 0x20; break;
	case 14: result = (byte *)table->shape_lists.address + index * 0x38; break;
	case 15: result = (byte *)table->shape_trees.address + index * 0x14; break;
	case 6: result = (byte *)table->phantom_shapes.address + index * 0x20; break;
	}
	return result;
}
