/* Flock members form a chain of object indices. Steering uses this chain to visit the
   creatures in a flock and compare their directions. */

#ifndef SCENARIO_FLOCKS_H
#define SCENARIO_FLOCKS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

struct s_flock_member
{
	long flock_index;
	byte unknown04[4];
	long next_object_index;
};

/* Flock creatures use controller type 1 at offset 0x134 to indicate a membership record. */
struct s_flock_object
{
	byte unknown000[0x134];
	long controller_type;
	byte unknown138[2];
	short flock_member_offset;
};

struct s_flock_object_header
{
	byte unknown00[8];
	s_flock_object *object;
};

inline s_flock_member *flock_object_get_member(s_flock_object *object)
{
	s_flock_member *member;
	if (object->controller_type == 1)
		member = (s_flock_member *)((byte *)object + object->flock_member_offset);
	else
		member = NULL;
	return member;
}

struct s_flock_member_iterator
{
	long next_object_index;
	long object_index;
};

/* Like flock_member_iterator_next, this records the current index and returns NULL at the end.
   An object without a membership record ends the walk after that object. */
PRIVATE __forceinline s_flock_object *flock_member_iterator_next_inlined(s_flock_member_iterator *iterator)
{
	long current_index = iterator->next_object_index;
	s_flock_object *member_object = NULL;
	iterator->object_index = current_index;
	if (current_index != NONE)
	{
		member_object = ((s_flock_object_header *)g_object_headers->data)[current_index & 0xffff].object;
		s_flock_member *membership = flock_object_get_member(member_object);
		iterator->next_object_index = membership ? membership->next_object_index : NONE;
	}
	return member_object;
}

/* Both flock_compute_boundary_steering and flock_member_update_steering sum the components
   in k, j, i order to match the original code. */
PRIVATE __forceinline real vector3d_dot_product_zyx(vector3f const *left, vector3f const *right)
{
	real product = left->k * right->k;
	product += left->j * right->j;
	product += left->i * right->i;
	return product;
}

#endif
