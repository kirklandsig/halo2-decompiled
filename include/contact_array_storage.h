/* The contact solver keeps a table of contact IDs and an array of contact points for each pair of bodies. */

#ifndef CONTACT_ARRAY_STORAGE_H
#define CONTACT_ARRAY_STORAGE_H

#include "physics_allocator.h"

#define k_contact_array_borrowed_flag 0x80000000
#define k_contact_array_capacity_mask 0x7fffffff
#define k_contact_array_storage_tag 0x12
#define k_contact_point_bytes 32

struct s_havok_solver_contact_point;

/* Size and capacity count elements. The high bit of capacity marks borrowed storage. */
template<class T>
struct c_contact_array_storage
{
	T *data;
	long size;
	union
	{
		long capacity_and_flags;
		unsigned long capacity;
	};
};

/* c_havok_contact_constraint uses these arrays in the PC build. The update view
   s_havok_contact_constraint_prefix has no array destructors. Each ID maps to a point
   index. A free ID holds 0xff. */
struct c_contact_id_storage : c_contact_array_storage<unsigned char>
{
	~c_contact_id_storage();
};

/* The solver stores a position and a normal per contact. The fourth component of position
   holds the signed separation of the two surfaces. */
struct c_contact_point_storage : c_contact_array_storage<s_havok_solver_contact_point>
{
	~c_contact_point_storage();
};

__forceinline c_contact_id_storage::~c_contact_id_storage()
{
	if ((capacity & k_contact_array_borrowed_flag) == 0)
	{
		havok_allocator()->release(data, capacity & k_contact_array_capacity_mask, k_contact_array_storage_tag);
	}
}

__forceinline c_contact_point_storage::~c_contact_point_storage()
{
	if ((capacity & k_contact_array_borrowed_flag) == 0)
	{
		havok_allocator()->release(data, (capacity & k_contact_array_capacity_mask) * k_contact_point_bytes,
			k_contact_array_storage_tag);
	}
}

#endif
