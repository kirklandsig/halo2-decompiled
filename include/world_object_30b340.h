#ifndef WORLD_OBJECT_30B340_H
#define WORLD_OBJECT_30B340_H
// Havok (third-party physics library): a reference-counted object that keeps
// a reference to the object it is given and a list whose owner it is
// (constructor 0x30b340).
#include "reference_holder_30b3a0.h"

struct list_30b340
{
	long field_0;
	void *owner;
	class_30d130 elements;

	list_30b340() : field_0(0), owner(0) {}
	~list_30b340()
	{
		if ((elements.capacity_and_flags & 0x80000000) == 0)
		{
			element_30b3a0 *block = elements.data;
			g_memory_2d88a0->release_block(block, (elements.capacity_and_flags & 0x7fffffff) * sizeof(element_30b3a0), 0x12);
		}
	}
};

// The value is initialized before the two handle words are cleared.
struct handle_value_30b340
{
	long value;
	handle_value_30b340(long initial) : value(initial) {}
};

struct handle_30b340
{
	long field_0;
	long field_4;
	handle_value_30b340 value;

	handle_30b340() : field_0(0), field_4(0), value(2) {}
	handle_30b340(long initial) : value(initial)
	{
		field_0 = 0;
		field_4 = 0;
	}
	handle_30b340(long initial, int) : field_0(0), value(initial)
	{
		field_4 = 0;
	}
};

class class_30b340 : public c_reference_a9f20
{
public:
	long field_8;
	body_30b3a0 body;
	handle_30b340 handle;
	list_30b340 list;

	class_30b340(referenced_2d88a0 *object_, long value);
	class_30b340(description_312430 const *description);
	__forceinline class_30b340() : field_8(0), body(0) {}
	virtual ~class_30b340();
	virtual void *v3();
};

#endif
