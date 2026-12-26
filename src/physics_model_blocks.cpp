// @flags /O2 /Ob1 /Gr
/* Access to the tag blocks of a physics model: the constraints (joints) of six kinds, a walk over all of
   them, and the shapes that the model's tag refers to by type and index. A tag block is an array in the
   loaded tag, given by its count and address. */

#include "base_definitions.h"
#include "impacts.h"
#include "physics_model_blocks.h"
#include "physics_constraint_iterator.h"

enum
{
	_physics_constraint_hinge = 0,
	_physics_constraint_limited_hinge = 1,
	_physics_constraint_ragdoll = 2,
	_physics_constraint_spring = 3,
	_physics_constraint_ball_and_socket = 4,
	_physics_constraint_prismatic = 5
};

enum
{
	k_hinge_constraint_size = 0x78,
	k_limited_hinge_constraint_size = 0x84,
	k_ragdoll_constraint_size = 0x94,
	k_spring_constraint_size = 0x7c,
	k_ball_and_socket_constraint_size = 0x78,
	k_prismatic_constraint_size = 0x84
};

/* The types that a shape key in the tag can name. They differ from the kinds in e_havok_shape_type. */
enum
{
	_physics_shape_sphere = 0,
	_physics_shape_capsule = 1,
	_physics_shape_box = 2,
	_physics_shape_triangle = 3,
	_physics_shape_convex_hull = 4,
	_physics_shape_sphere_set = 5,
	_physics_shape_phantom = 6,
	_physics_shape_list = 14,
	_physics_shape_tree = 15
};

/* The tag data in front of the shape in most elements, k_physics_model_shape_header_size in physics_part_tables.h. */
#define k_tag_shape_header_size 0x20

// Returns the tag block that holds the model's constraints of one kind and writes the size of its elements.
// The key must name one of the six constraint types above. Its index is not read.
// @retail 0x1eb1b0
s_impact_tag_block *physics_model_constraint_block_get(
	byte *physics_model,
	s_physics_model_shape_key const *key,
	long *element_size)
{
	s_impact_tag_block *block;

	switch (key->type)
	{
	case _physics_constraint_hinge:
		block = &((s_shape_block_table *)physics_model)->hinges;
		*element_size = k_hinge_constraint_size;
		break;
	case _physics_constraint_limited_hinge:
		block = &((s_shape_block_table *)physics_model)->limited_hinges;
		*element_size = k_limited_hinge_constraint_size;
		break;
	case _physics_constraint_ragdoll:
		block = &((s_shape_block_table *)physics_model)->ragdolls;
		*element_size = k_ragdoll_constraint_size;
		break;
	case _physics_constraint_spring:
		block = &((s_shape_block_table *)physics_model)->springs;
		*element_size = k_spring_constraint_size;
		break;
	case _physics_constraint_ball_and_socket:
		block = &((s_shape_block_table *)physics_model)->ball_and_socket_joints;
		*element_size = k_ball_and_socket_constraint_size;
		break;
	case _physics_constraint_prismatic:
		block = &((s_shape_block_table *)physics_model)->prismatic_joints;
		*element_size = k_prismatic_constraint_size;
		break;
	default:
		__assume(0);
	}
	return block;
}

// Puts the iterator at the model's first constraint, skipping empty blocks. Both iterator functions stop at the
// prismatic block even when it is exhausted. physics_model_constraint_iterator_get_element then returns NULL.
// The volatile local here and in physics_model_constraint_iterator_advance matches the original's code.
// @retail 0x1eb110
void physics_model_constraint_iterator_begin(s_physics_constraint_iterator *iterator)
{
	byte *volatile element;
	iterator->type = _physics_constraint_hinge;
	iterator->index = 0;
	s_physics_model_shape_key *key = (s_physics_model_shape_key *)&iterator->type;
	for (;;)
	{
		long element_size;
		s_impact_tag_block *block = physics_model_constraint_block_get(iterator->physics, key, &element_size);
		if (key->index < block->count)
		{
			byte *constraint = block->address + key->index * element_size;
			element = constraint;
			if (constraint)
				break;
		}
		if (key->type >= _physics_constraint_prismatic)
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
		long element_size;
		s_impact_tag_block *block = physics_model_constraint_block_get(iterator->physics, key, &element_size);
		if (key->index < block->count)
		{
			byte *constraint = block->address + key->index * element_size;
			element = constraint;
			if (constraint)
				break;
		}
		if (key->type >= _physics_constraint_prismatic)
			break;
		key->type++;
		iterator->index = 0;
	}
}

// Resolves a tag key to the shape constructed by physics_model_construct_shapes.
// Spheres and boxes return their transform wrappers. Lists, trees and phantoms start at the element
// itself. Other shapes follow the 0x20-byte tag header. An unknown type returns NULL. The index is unchecked.
// @retail 0x1eaf30
void *physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index)
{
	void *result = NULL;
	switch (type)
	{
	case _physics_shape_sphere:
		result = (byte *)table->spheres.address + index * k_sphere_element_size + k_sphere_transform_offset;
		break;
	case _physics_shape_sphere_set:
		result = (byte *)table->sphere_sets.address + index * k_sphere_set_element_size + k_tag_shape_header_size;
		break;
	case _physics_shape_capsule:
		result = (byte *)table->capsules.address + index * k_capsule_element_size + k_tag_shape_header_size;
		break;
	case _physics_shape_box:
		result = (byte *)table->boxes.address + index * k_box_element_size + k_box_transform_offset;
		break;
	case _physics_shape_triangle:
		result = (byte *)table->triangles.address + index * k_triangle_element_size + k_tag_shape_header_size;
		break;
	case _physics_shape_convex_hull:
		result = (byte *)table->convex_hulls.address + index * k_convex_hull_element_size + k_tag_shape_header_size;
		break;
	case _physics_shape_list:
		result = (byte *)table->shape_lists.address + index * k_shape_list_element_size;
		break;
	case _physics_shape_tree:
		result = (byte *)table->shape_trees.address + index * k_shape_tree_element_size;
		break;
	case _physics_shape_phantom:
		result = (byte *)table->phantom_shapes.address + index * k_phantom_shape_element_size;
		break;
	}
	return result;
}
