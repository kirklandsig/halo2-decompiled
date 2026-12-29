// @flags /O2 /GL- /GX
// The registry owns a copy of each physics object name and looks it up by object address.
// physlib_service_free, which takes back the memory of a physics service whose construction failed, is here too.
#include "reference_name_registry.h"
#include "physlib_string_operations.h"
#include "physlib_memory_pools.h"
#include "physlib_string_duplicate.h"
#include "physlib_stream_services.h"

#define k_physlib_object_has_name_flag 0x8000
#define k_physlib_object_size_mask 0x7fff

c_reference_name_registry *g_physlib_object_name_registry;

// Starts with an empty table and one reference.
// @retail 0x2d7270
c_reference_name_registry::c_reference_name_registry()
{
}

// Allocates and constructs the registry.
// @retail 0x2d73a0
c_reference_name_registry *__cdecl physlib_object_name_registry_create()
{
	return new c_reference_name_registry;
}

// Frees a shared physics service's block if construction fails.
// The block must start with a c_sized_reference_base layout and hold its byte size in size_and_flags.
// @retail 0x2d7100
void __cdecl physlib_service_free(void *object)
{
	g_physlib_block_allocator->release_block(object,
		((c_sized_reference_base *)object)->size_and_flags, k_physlib_service_allocation_tag);
}

// @retail 0x2d70f0 destructor s_physlib_name_table

// @retail 0x2d72c0 deleting c_reference_name_registry

// Frees every copied name string still stored in the table.
// @retail 0x2d72f0
c_reference_name_registry::~c_reference_name_registry()
{
	int index = names.first();
	for (;;)
	{
		s_physlib_hash_index_validity valid = names.is_valid(index);
		if (!valid.value)
		{
			break;
		}
		void *name = (void *)names.value_at(index);
		((c_physlib_abstract_allocator *)g_physlib_memory_allocator)->deallocate(name);
		index = names.next(index);
	}
}

// Copies the object's registered name into the buffer and returns its full length.
// If the length reaches size, the copy has no terminator. A missing name leaves the buffer untouched
// and returns zero.
// @retail 0x2d7120
unsigned int c_reference_name_registry::copy_name(c_physlib_object_base const *object, char *buffer, unsigned int size)
{
	unsigned long index = names.find((unsigned long)object);
	s_physlib_hash_index_validity valid = names.is_valid(index);
	if (valid.value)
	{
		char const *name = (char const *)names.value_at(index);
		physlib_string_copy_bounded(buffer, name, size);
		return physlib_string_get_length(name);
	}
	return 0;
}

// Stores a copy of the object's name. Null removes the entry.
// The registry frees the old string before it copies the new one, so name must not point into the old string.
// @retail 0x2d7180
void c_reference_name_registry::set_name(c_physlib_object_base const *object, char const *name)
{
	unsigned long index = names.find((unsigned long)object);
	s_physlib_hash_index_validity valid = names.is_valid(index);
	if (valid.value)
	{
		void *old_name = (void *)names.value_at(index);
		((c_physlib_abstract_allocator *)g_physlib_memory_allocator)->deallocate(old_name);
		if (name)
		{
			names.store_value_at(index, (unsigned long)physlib_string_allocate_copy(name));
		}
		else
		{
			names.physlib_hash_table_remove_slot(index);
		}
	}
	else if (name)
	{
		names.physlib_hash_table_insert((unsigned long)object, (unsigned long)physlib_string_allocate_copy(name));
	}
}

// Copies up to size bytes of the name and returns its full length. A full buffer has no terminator.
// A clear name flag skips the registry lookup. A clear flag or missing entry returns zero
// and leaves the buffer untouched.
// @retail 0x2d7210
unsigned int c_physlib_object_base::copy_name(char *buffer, unsigned int size)
{
	if (size_and_flags & k_physlib_object_has_name_flag)
	{
		return g_physlib_object_name_registry->copy_name(this, buffer, size);
	}
	return 0;
}

// Gives the object a name, or removes it if name is null. The object's name flag follows the registry.
// @retail 0x2d7240
void c_physlib_object_base::set_name(char const *name)
{
	g_physlib_object_name_registry->set_name(this, name);
	if (name)
	{
		size_and_flags |= k_physlib_object_has_name_flag;
	}
	else
	{
		size_and_flags &= k_physlib_object_size_mask;
	}
}
