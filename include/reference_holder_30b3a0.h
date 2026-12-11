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

// Four broad-phase words, including the type and the query filter value.
struct filter_info_30b480
{
	long field_1c;
	long field_20;
	long type;
	long filter;

	__forceinline filter_info_30b480() : field_1c(0), field_20(0), type(2), filter(0) {}
	explicit filter_info_30b480(long value) : field_1c(0), type(value)
	{
		field_20 = 0;
		filter = 0;
	}
};

// the shape with what goes with it, the object that owns them, and the
// elements
struct collidable_30b3a0
{
	body_30b3a0 body;
	filter_info_30b480 info;
	void *owner;
	elements_30b3a0 elements;

	__forceinline collidable_30b3a0() : body(0), owner(0) {}
	collidable_30b3a0(referenced_2d88a0 *shape, long value)
		: body(shape), info(value), owner(0)
	{
	}
};

class class_30b3a0 : public c_reference_a9f20
{
public:
	// built from a description: its shape and a byte from the description,
	// the rest set by 0x3124c0
	class_30b3a0(description_312430 const *description);

	// A query volume starts with an empty shape owner and its broad-phase type.
	__forceinline class_30b3a0() : field_8(0) {}

	long field_8;
	collidable_30b3a0 collidable;

	virtual ~class_30b3a0();
	virtual void *v3();
};

#endif
