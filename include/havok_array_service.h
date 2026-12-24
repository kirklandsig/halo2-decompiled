#ifndef HAVOK_ARRAY_SERVICE_H
#define HAVOK_ARRAY_SERVICE_H
// Havok (third-party physics library): one of the services the library
// creates at start-up (havok_service_registration.cpp registers it).
#include "havok_referenced_objects.h"

// an array of 8-byte elements, empty and not owning its storage at first;
// its storage goes back to the allocator unless the array does not own it
// (top bit of the capacity)
struct s_havok_service_array
{
	void *data;
	long count;
	unsigned long capacity_and_flags;

	s_havok_service_array() : data(0), count(0), capacity_and_flags(0x80000000) {}

	~s_havok_service_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * 8, 0x12);
		}
	}
};

// an object holding such an array. Retail's table is 0x4123d8, its deleting
// destructor (0x2dc190); the destructor is 0x2dc1c0 and the factory havok_array_service_make.
class c_havok_array_service : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x13)

	s_havok_service_array items;
};

typedef char assert_array_owner_2dc150_size[(sizeof(c_havok_array_service) == 0x14) ? 1 : -1];
#endif
