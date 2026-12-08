#ifndef REFERENCE_HOLDER_30B3A0_H
#define REFERENCE_HOLDER_30B3A0_H
// Havok (third-party physics library): an object holding a reference to a
// shape and an array of 8-byte elements (built from a description, 0x312590;
// destructor 0x30b3a0, deleting destructor 0x30b590).
#include "unknown_0a9f20.h"
#include "reference_counted_2d88a0.h"
#include "description_312430.h"
#include "collidable_state_30b340.h"

struct element_30b3a0
{
	long field_0;
	long field_4;
};

// The shape owner returns this array's eight-byte entries with tag 0x12.
class class_30d130
{
public:
	element_30b3a0 *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };

	class_30d130() : data(0), size(0), capacity(0x80000000) {}
	void release();
};

struct elements_30b3a0 : public class_30d130
{
	~elements_30b3a0()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			element_30b3a0 *block = data;
			g_memory_2d88a0->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(element_30b3a0), 0x12);
		}
	}
};

#include "world_object_30b340.h"

#endif
