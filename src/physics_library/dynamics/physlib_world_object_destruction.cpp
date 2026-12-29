// @flags /O2 /GL- /GX
// A physics world object holds a reference to its collision shape and owns its property array.
// Destruction releases the shape first, then the array. The first four functions belong to the reference
// object that every world object is built on. They cover its name, its type and the request to add another
// object to it, which it ignores.
#include "physlib_shape_owner.h"
#include "physlib_world_object.h"
#include "physlib_reference.h"
#include "layout_checks.h"
#include "physlib_object_base.h"
#include "observed_query_volume.h"
#include "physlib_base_type_descriptor.h"
#include "physlib_class_descriptors.h"

// Copies the object's registered name into the buffer and returns its full length.
// An unnamed object returns zero and leaves the buffer untouched. A name that fills the buffer leaves
// no terminator. The reference object uses the same flags and name registry as c_physlib_object_base,
// where bit 15 marks a registered name.
unsigned int c_reference_object::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

// Registers a name for the object. A null name removes the registry entry and clears the flag.
void c_reference_object::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}

// Returns the type information shared by reference objects.
void *c_reference_object::get_type_descriptor()
{
	return physlib_get_base_type_descriptor();
}

// Ignores requests to add another object to this base object.
void c_reference_object::add_referenced_object(dword unused)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::add_referenced_object(unused);
}

class c_physlib_releasable_shape
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Releases the owner's reference to its collision shape. Shapes in the map's tag data
// keep one reference even when the last owner releases them.
// @retail 0x30b3a0
c_physlib_world_shape_owner::~c_physlib_world_shape_owner()
{
	c_physlib_referenced_object *object = collidable.body.shape;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// Slot 0 runs the deleting destructor without a null check to match the original's code.
				// A flag of 1 tells it to free the storage too.
				((c_physlib_releasable_shape *)object)->destroy(k_physlib_destroy_free_storage_flag);
			}
		}
	}
}

// Destroys the query volume and frees its storage on request. The compiler generates this deleting
// destructor, so no source stands below the mark. The destructor in physlib_query_volume_destruction.cpp
// notifies the remaining destruction listeners before the base releases the shape.
// @retail 0x30b450 deleting c_physlib_observed_query_volume

// These two views of a world object place the shape pointer at offset 0xc and the
// array of eight-byte properties at offset 0x30. The array's destructor runs after
// the shape reference is released.
CHECK_SIZE(c_physlib_world_object, sizeof(c_physlib_world_shape_owner));
CHECK_LAYOUT(offsetof(c_physlib_world_object, body) == offsetof(c_physlib_world_shape_owner, collidable));
CHECK_LAYOUT(offsetof(c_physlib_world_object, list) + offsetof(s_physlib_world_object_properties, elements) ==
	offsetof(c_physlib_world_shape_owner, properties));

// Return the class descriptor for the common base of entities and query volumes.
// Both views return the same descriptor.
void *c_physlib_world_shape_owner::get_type_descriptor()
{
	return physlib_world_object_get_class();
}

void *c_physlib_world_object::get_type_descriptor()
{
	return physlib_world_object_get_class();
}

// Releases the shape before the property list destroys its array.
c_physlib_world_object::~c_physlib_world_object()
{
	if (body.shape)
	{
		physlib_reference_remove((c_physlib_reference_counted *)body.shape);
	}
}
