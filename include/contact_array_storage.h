// Two arrays of the physics library that free their storage when they are destroyed: one of bytes, for the
// ids of contacts, and one of contact points of 32 bytes.

#ifndef CONTACT_ARRAY_STORAGE_H
#define CONTACT_ARRAY_STORAGE_H
#include "physics_allocator.h"

struct s_havok_solver_contact_point;

// The sign bit of the capacity marks storage that the array does not own and so does not free.
template<class T>
struct c_contact_array_storage
{
	T *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };
};

struct c_contact_id_storage : c_contact_array_storage<unsigned char>
{
	~c_contact_id_storage();
};

struct c_contact_point_storage : c_contact_array_storage<s_havok_solver_contact_point>
{
	~c_contact_point_storage();
};

__forceinline c_contact_id_storage::~c_contact_id_storage()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, capacity & 0x7fffffff, 0x12);
	}
}

__forceinline c_contact_point_storage::~c_contact_point_storage()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 32, 0x12);
	}
}

#endif
