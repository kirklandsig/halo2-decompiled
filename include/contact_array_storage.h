#ifndef CONTACT_ARRAY_STORAGE_H
#define CONTACT_ARRAY_STORAGE_H
#include "physics_allocator.h"

struct s_havok_solver_contact_point;

// The sign bit of an array's capacity marks storage it does not own.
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

// Verified at 0x2e1800.
__forceinline c_contact_id_storage::~c_contact_id_storage()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, capacity & 0x7fffffff, 0x12);
	}
}

// Verified at 0x309930.
__forceinline c_contact_point_storage::~c_contact_point_storage()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 32, 0x12);
	}
}

#endif
