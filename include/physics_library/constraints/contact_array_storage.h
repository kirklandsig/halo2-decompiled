/* The contact solver keeps a table of contact IDs and an array of contact points for each pair of bodies. */

#ifndef CONTACT_ARRAY_STORAGE_H
#define CONTACT_ARRAY_STORAGE_H

#include "physics_allocator.h"
#include "physlib_referenced_objects.h"

#define k_contact_point_bytes 32

struct s_physlib_solver_contact_point;

/* Size and capacity count elements. The high bit of capacity marks borrowed storage. */
template<class T>
struct c_contact_array_storage
{
	T *data;
	long size;
	long capacity_and_flags;
};

/* Each contact ID maps to a point index. A free ID holds 0xff.
   With GAME_BUILD set, c_physlib_contact_constraint uses this type and c_contact_point_storage.
   The update view s_physlib_contact_constraint_prefix shares their storage and has no array destructors. */
struct c_contact_id_storage : c_contact_array_storage<unsigned char>
{
	~c_contact_id_storage();
};

/* The solver stores a position and a normal per contact. The fourth component of position
   holds the signed separation of the two surfaces. */
struct c_contact_point_storage : c_contact_array_storage<s_physlib_solver_contact_point>
{
	~c_contact_point_storage();
};

__forceinline c_contact_id_storage::~c_contact_id_storage()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data, capacity_and_flags & k_physlib_array_capacity_mask,
			k_physlib_array_block_tag);
	}
}

__forceinline c_contact_point_storage::~c_contact_point_storage()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data, (capacity_and_flags & k_physlib_array_capacity_mask) * k_contact_point_bytes,
			k_physlib_array_block_tag);
	}
}

#endif
