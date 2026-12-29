/* The registry of the names of physics objects. It maps an object's address to a copy of its name.
   An object with a registered name has the name bit set in size_and_flags and looks its name up here. */

#ifndef REFERENCE_NAME_REGISTRY_H
#define REFERENCE_NAME_REGISTRY_H

#include "physlib_object_base.h"
#include "physlib_hash_table.h"
#include "physlib_sized_reference.h"

/* The table maps object addresses to names. It has its own type so its implicit destructor calls
   the base destructor. Written this way to match the original's code. */
struct s_physlib_name_table : c_physlib_hash_table
{
	s_physlib_name_table();
};

/* The registry owns copies of the names and frees them when it is destroyed. Its block's size is kept in
   size_and_flags, because the allocator needs it to take the block back. */
class c_reference_name_registry : public c_sized_reference_base
{
	enum { _physlib_memory_class_service = 0x13 };

public:
	s_physlib_name_table names;

	c_reference_name_registry();
	virtual ~c_reference_name_registry();

	static void *operator new(unsigned int size)
	{
		c_reference_name_registry *object = (c_reference_name_registry *)
			g_physlib_block_allocator->allocate_block(size, _physlib_memory_class_service);
		object->size_and_flags = (unsigned short)size;
		return object;
	}

	static void __cdecl operator delete(void *object)
	{
		g_physlib_block_allocator->release_block(object,
			((c_reference_name_registry *)object)->size_and_flags, _physlib_memory_class_service);
	}

	/* Copies up to size bytes of the object's name into buffer and returns its full length.
	   If the copy fills the buffer, there is no room for a terminator.
	   If the object has no name, the buffer stays untouched and the result is zero. */
	unsigned int copy_name(c_physlib_object_base const *object, char *buffer, unsigned int size);

	/* Stores a copy of the given name. A null name removes the entry.
	   The caller c_physlib_object_base::set_name updates the object's name bit. */
	void set_name(c_physlib_object_base const *object, char const *name);
};

extern c_reference_name_registry *g_physlib_object_name_registry;

#endif
