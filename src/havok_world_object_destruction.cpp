// @flags /O2 /GL- /GX
// A physics world object holds a reference to its collision shape and owns its property array.
// Destruction releases the shape first, then the array.
#include "havok_shape_owner.h"
#include "havok_world_object.h"
#include "havok_reference.h"
#include <stddef.h>
#include "havok_bsp_surface_keys.h"
#include "observed_query_volume.h"

c_havok_type_descriptor *__cdecl havok_get_base_type_descriptor();

// The reference object uses the same flags and name registry as c_a. Bit 15 marks a registered name.
// The name lookup returns the full length even when the buffer holds only part of the name.
unsigned int c_reference_object::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

// A null name removes the registry entry and clears the flag.
void c_reference_object::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

// Slot 3 of the reference object's table at 0x452c1c returns the root type descriptor.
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

// Shapes in the map's tag data keep one reference even when the last owner releases them.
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
				// Slot 0 runs the deleting destructor without a null check to match the original's code.
				((c_havok_releasable_shape *)object)->destroy(1);
			}
		}
	}
}

// The volume notifies its remaining listeners before it releases the shape.
// @retail 0x30b450 deleting c_havok_observed_query_volume

// Both constructors install the five-slot table at 0x413790. Both layouts place the shape pointer
// at offset 0xc and the array of eight-byte properties at offset 0x30.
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
