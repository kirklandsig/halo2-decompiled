// @flags /O2 /GL- /GX
// The registry owns a copy of each physics object name and looks it up by object address.
#include "reference_name_registry.h"
#include "havok_string_operations.h"
#include "havok_memory_pools.h"
#include "havok_string_duplicate.h"

enum
{
	_havok_memory_class_service = 0x13
};

#define k_havok_object_has_name_flag 0x8000
#define k_havok_object_size_mask 0x7fff

c_reference_name_registry *g_havok_object_name_registry;

// @retail 0x2d7270
c_reference_name_registry::c_reference_name_registry()
{
}

// @retail 0x2d73a0
c_reference_name_registry *__cdecl havok_object_name_registry_create()
{
	return new c_reference_name_registry;
}

// Shared services store the block size that the allocator needs when they are freed.
// @retail 0x2d7100
void __cdecl havok_service_free(void *object)
{
	g_havok_block_allocator->release_block(object,
		((c_reference_name_registry *)object)->size_and_flags, _havok_memory_class_service);
}

// @retail 0x2d70f0 destructor s_havok_name_table

// @retail 0x2d72c0 deleting c_reference_name_registry

// Frees every copied name string still stored in the table.
// @retail 0x2d72f0
c_reference_name_registry::~c_reference_name_registry()
{
	int index = names.first();
	for (;;)
	{
		s_havok_hash_index_validity valid = names.is_valid(index);
		if (!valid.value)
		{
			break;
		}
		void *name = (void *)names.word_at(index);
		((c_havok_abstract_allocator *)g_havok_memory_allocator)->deallocate(name);
		index = names.next(index);
	}
}

// Copies the object's registered name into the buffer and returns its full length.
// If the length reaches size, the copy has no terminator. A missing name leaves the buffer untouched
// and returns zero.
// @retail 0x2d7120
unsigned int c_reference_name_registry::copy_name(c_havok_object_base const *object, char *buffer, unsigned int size)
{
	unsigned long index = names.find((unsigned long)object);
	s_havok_hash_index_validity valid = names.is_valid(index);
	if (valid.value)
	{
		char const *name = (char const *)names.word_at(index);
		havok_string_copy_bounded(buffer, name, size);
		return havok_string_get_length(name);
	}
	return 0;
}

// A null name removes the entry and frees the old string.
// @retail 0x2d7180
void c_reference_name_registry::set_name(c_havok_object_base const *object, char const *name)
{
	unsigned long index = names.find((unsigned long)object);
	s_havok_hash_index_validity valid = names.is_valid(index);
	if (valid.value)
	{
		void *old_name = (void *)names.word_at(index);
		((c_havok_abstract_allocator *)g_havok_memory_allocator)->deallocate(old_name);
		if (name)
		{
			names.store_word_at(index, (unsigned long)havok_string_allocate_copy(name));
		}
		else
		{
			names.havok_hash_table_remove_slot(index);
		}
	}
	else if (name)
	{
		names.havok_hash_table_insert((unsigned long)object, (unsigned long)havok_string_allocate_copy(name));
	}
}

// Copies the object's name from the registry and returns its full length. Unnamed objects skip the lookup.
// @retail 0x2d7210
unsigned int c_havok_object_base::copy_name(char *buffer, unsigned int size)
{
	if (size_and_flags & k_havok_object_has_name_flag)
	{
		return g_havok_object_name_registry->copy_name(this, buffer, size);
	}
	return 0;
}

// Updates the registry and keeps the object's name flag in sync.
// @retail 0x2d7240
void c_havok_object_base::set_name(char const *name)
{
	g_havok_object_name_registry->set_name(this, name);
	if (name)
	{
		size_and_flags |= k_havok_object_has_name_flag;
	}
	else
	{
		size_and_flags &= k_havok_object_size_mask;
	}
}
