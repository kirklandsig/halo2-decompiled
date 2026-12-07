#ifndef SWEEP_SHORT_STORAGE_H
#define SWEEP_SHORT_STORAGE_H
#include "physics_allocator.h"

// The endpoint lists own 16-bit slots unless they refer to their stack
// block. The same header is used to construct, renumber and destroy them.
struct array_shorts_2e1850
{
	short *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	array_shorts_2e1850() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~array_shorts_2e1850();
};
struct shorts_2e1850 : array_shorts_2e1850
{
	short *stack_block;
	long stack_capacity;

	shorts_2e1850(long capacity);
	~shorts_2e1850();
};

#include "../src/unknown_2e17d0.cpp"
#endif
