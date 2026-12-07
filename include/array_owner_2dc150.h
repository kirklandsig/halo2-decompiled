#ifndef ARRAY_OWNER_2DC150_H
#define ARRAY_OWNER_2DC150_H
// Havok (third-party physics library): one of the services the library
// creates at start-up (unknown_2d7540.cpp registers it).
#include "reference_counted_2d88a0.h"

// an array of 8-byte elements, empty and not owning its storage at first;
// its storage goes back to the allocator unless the array does not own it
// (top bit of the capacity)
struct array_2dc1c0
{
	void *data;
	long count;
	unsigned long capacity_and_flags;

	array_2dc1c0() : data(0), count(0), capacity_and_flags(0x80000000) {}

	~array_2dc1c0()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_memory_2d88a0->release_block(data, (capacity_and_flags & 0x7fffffff) * 8, 0x12);
		}
	}
};

// an object holding such an array. Retail's table is 0x4123d8, its deleting
// destructor (0x2dc190); the destructor is 0x2dc1c0 and the factory 0x2dc150.
class array_owner_2dc150 : public referenced_2d88a0
{
public:
	REFERENCED_NEW_2D88A0(0x13)

	array_2dc1c0 items;
};

typedef char assert_array_owner_2dc150_size[(sizeof(array_owner_2dc150) == 0x14) ? 1 : -1];
#endif
