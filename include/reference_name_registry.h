#ifndef REFERENCE_NAME_REGISTRY_H
#define REFERENCE_NAME_REGISTRY_H
// Havok (third-party physics library): the registry that keeps the names of objects, apart from the objects
// themselves. An object with a name has bit 0x8000 set in its flags.

#include "havok_bsp_surface_keys.h"
#include "havok_hash_table.h"
#include "havok_sized_reference.h"

// The names by the address of their object. It is a type of its own, with an implicit destructor that calls the
// one of the base class, to match the original's code.
struct s_havok_name_table : c_havok_hash_table
{
	s_havok_name_table();
};

// The registry owns copies of the names and frees them when it is destroyed. Its block's size is kept in
// memory_size, because the allocator needs it to take the block back; 0x13 is the allocation category.
class c_reference_name_registry : public c_sized_reference_base
{
public:
	c_reference_name_registry();
	virtual ~c_reference_name_registry();

	static void *operator new(unsigned int size)
	{
		c_reference_name_registry *object = (c_reference_name_registry *)
			g_havok_block_allocator->allocate_block(size, 0x13);
		object->memory_size = (unsigned short)size;
		return object;
	}
	s_havok_name_table names;

	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_reference_name_registry *)object)->memory_size, 0x13);
	}

	// Copies the object's name into the buffer and returns the length of the whole name, or 0 without a name.
	// The copy has no terminating zero when the name is as long as the buffer or longer.
	unsigned int copy_name(c_a const *object, char *buffer, unsigned int size);
	// Replaces the object's name with a copy of the given one; a null name removes the entry.
	void set_name(c_a const *object, char const *name);
};

extern c_reference_name_registry *g_havok_object_name_registry;

#endif
