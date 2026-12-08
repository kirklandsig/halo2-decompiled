// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding a reference to
// another and an array of 8-byte elements lets go of both when destroyed.
#include "reference_holder_30b3a0.h"
#include "world_object_30b340.h"
#include "havok_reference.h"
#include <stddef.h>
#include "unknown_1efac0.h"
#include "listened_object_315950.h"

eight_values_2d96c0 *__cdecl function_2d70e0();

// Retail 0x452c1c. This reference prefix has the same name and flag fields
// as c_a. Its third operation returns the common descriptor.
unsigned int c_reference_a9f20::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_reference_a9f20::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

void *c_reference_a9f20::v3()
{
	return function_2d70e0();
}

void c_reference_a9f20::v4(dword unused)
{
	((c_a *)this)->c_a::v4(unused);
}

bool __cdecl function_279740(long value);

class deletable_30b3a0
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// @retail 0x30b3a0
class_30b340::~class_30b340()
{
	referenced_2d88a0 *object = body.shape;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (function_279740((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// the deleting destructor, first in the vtable, without the
				// null test `delete` adds
				((deletable_30b3a0 *)object)->destroy(1);
			}
		}
	}
}

// the deleting destructor of the object that tells its listeners it is going
// @retail 0x30b450 deleting class_315950

struct s_class_descriptor_315b40;
s_class_descriptor_315b40 *__cdecl function_315b40();

void *class_30b340::v3()
{
	return function_315b40();
}
