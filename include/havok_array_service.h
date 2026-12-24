#ifndef HAVOK_ARRAY_SERVICE_H
#define HAVOK_ARRAY_SERVICE_H
// Havok (third-party physics library): one of the services the library creates at start-up, a
// reference-counted object that keeps a list of 8-byte elements.
#include "havok_referenced_objects.h"

// An array of 8-byte elements, empty at first. The top bit of the capacity says that the array does not own
// its storage; without it the destructor gives the storage back to the allocator.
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

// The service itself, created by havok_array_service_make.
class c_havok_array_service : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x13)

	s_havok_service_array items;
};

typedef char assert_array_owner_2dc150_size[(sizeof(c_havok_array_service) == 0x14) ? 1 : -1];
#endif
