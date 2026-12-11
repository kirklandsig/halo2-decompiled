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
class_30b3a0::~class_30b3a0()
{
	referenced_2d88a0 *object = collidable.body.shape;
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

// Both constructors install the five-slot table at 0x413790. Each view
// owns the shape at 0xc and the same array of eight-byte elements at 0x30.
typedef char assert_holder_size[(sizeof(class_30b340) == sizeof(class_30b3a0)) ? 1 : -1];
typedef char assert_holder_shape[(offsetof(class_30b340, body) == offsetof(class_30b3a0, collidable)) ? 1 : -1];
typedef char assert_holder_elements[(offsetof(class_30b340, list) + offsetof(list_30b340, elements) ==
	offsetof(class_30b3a0, collidable) + offsetof(collidable_30b3a0, elements)) ? 1 : -1];

struct s_class_descriptor_315b40;
s_class_descriptor_315b40 *__cdecl function_315b40();

void *class_30b3a0::v3()
{
	return function_315b40();
}

void *class_30b340::v3()
{
	return function_315b40();
}

class_30b340::~class_30b340()
{
	if (body.shape)
	{
		havok_reference_remove((c_havok_reference_counted *)body.shape);
	}
}
