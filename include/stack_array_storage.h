#ifndef STACK_ARRAY_STORAGE_H
#define STACK_ARRAY_STORAGE_H

// The unwind records for these stack arrays destroy the owned buffer after
// returning the temporary stack block. The high capacity bit denotes storage
// that the buffer itself must leave alone.

struct element_2f9c10
{
	char bytes[0x100];
};

struct array_2f9c10
{
	element_2f9c10 *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	array_2f9c10() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~array_2f9c10();
};

struct stack_array_2f9c10 : array_2f9c10
{
	element_2f9c10 *stack_block;
	long stack_capacity;

	stack_array_2f9c10(long capacity);
	~stack_array_2f9c10();
};

#include "../src/unknown_2f9b10.cpp"
#endif
