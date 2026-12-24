// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding a reference to
// another and an array of 8-byte elements lets go of both when destroyed.
#include "reference_holder_30b3a0.h"
#include "world_object_30b340.h"
#include "havok_reference.h"
#include <stddef.h>
#include "havok_bsp_surface_keys.h"
#include "listened_object_315950.h"

c_havok_type_descriptor *__cdecl havok_get_base_type_descriptor();

// Retail 0x452c1c. This reference prefix has the same name and flag fields
// as c_a. Its third operation returns the common descriptor.
unsigned int c_reference_object::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_reference_object::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

void *c_reference_object::v3()
{
	return havok_get_base_type_descriptor();
}

void c_reference_object::v4(dword unused)
{
	((c_a *)this)->c_a::v4(unused);
}

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_releasable_shape
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Builds a collidable from object settings and releases its shape reference on destruction.
// @retail 0x30b3a0
c_havok_world_shape_owner::~c_havok_world_shape_owner()
{
	c_havok_referenced_object *object = collidable.body.shape;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// the deleting destructor, first in the vtable, without the
				// null test `delete` adds
				((c_havok_releasable_shape *)object)->destroy(1);
			}
		}
	}
}

// the deleting destructor of the object that tells its listeners it is going
// @retail 0x30b450 deleting c_havok_observed_query_volume

// Both constructors install the five-slot table at 0x413790. Each view
// owns the shape at 0xc and the same array of eight-byte elements at 0x30.
typedef char assert_holder_size[(sizeof(c_havok_world_object) == sizeof(c_havok_world_shape_owner)) ? 1 : -1];
typedef char assert_holder_shape[(offsetof(c_havok_world_object, body) == offsetof(c_havok_world_shape_owner, collidable)) ? 1 : -1];
typedef char assert_holder_elements[(offsetof(c_havok_world_object, list) + offsetof(s_havok_world_object_properties, elements) ==
	offsetof(c_havok_world_shape_owner, collidable) + offsetof(s_havok_world_collidable, elements)) ? 1 : -1];

struct s_havok_object_class_descriptor;
s_havok_object_class_descriptor *__cdecl havok_world_object_get_class();

void *c_havok_world_shape_owner::v3()
{
	return havok_world_object_get_class();
}

void *c_havok_world_object::v3()
{
	return havok_world_object_get_class();
}

c_havok_world_object::~c_havok_world_object()
{
	if (body.shape)
	{
		havok_reference_remove((c_havok_reference_counted *)body.shape);
	}
}
