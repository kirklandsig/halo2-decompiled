#ifndef REFERENCE_NAME_REGISTRY_H
#define REFERENCE_NAME_REGISTRY_H
// The registry stores physics object names separately from the objects themselves.
// Objects check flag 0x8000 before looking up their names.

#include "havok_bsp_surface_keys.h"
#include "havok_hash_table.h"
#include "havok_sized_reference.h"

// The table maps object addresses to names. It has its own type so its implicit destructor calls
// the base destructor. Written this way to match the original's code.
struct s_havok_name_table : c_havok_hash_table
{
	s_havok_name_table();
};

// The registry owns copies of the names and frees them when it is destroyed. Its block's size is kept in
// memory_size, because the allocator needs it to take the block back. The allocation category is 0x13.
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

	// Returns the full name length even if the copy fills the buffer and leaves no room for a terminator.
	// If the object has no name, the buffer stays untouched and the result is zero.
	unsigned int copy_name(c_havok_object_base const *object, char *buffer, unsigned int size);

	// Stores a copy of the given name. A null name removes the entry.
	void set_name(c_havok_object_base const *object, char const *name);
};

extern c_reference_name_registry *g_havok_object_name_registry;

#endif
