/* Physics objects keep a reference count and can register a name for as long as they live. */

#ifndef PHYSLIB_OBJECT_BASE_H
#define PHYSLIB_OBJECT_BASE_H

#include "base_definitions.h"
#include "physlib_referenced_objects.h"

#define k_physlib_object_has_name_flag 0x8000
#define k_physlib_object_size_mask 0x7fff

class c_physlib_type_descriptor;

extern c_physlib_type_descriptor g_physlib_base_type_descriptor;

/* An object with a reference count. The allocator stores the block size in bytes in the low 15 bits.
   The name registry uses the top bit. The matching c_sized_reference in counted_reference_objects.h
   starts with one reference. */
struct c_physlib_counted_object_base
{
	virtual ~c_physlib_counted_object_base() {}
	word size_and_flags;
	word reference_count;

	static __forceinline void __cdecl operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_counted_object_base *)block)->size_and_flags, k_physlib_reference_memory_class);
	}
};

/* Shapes, collision filters and the physics world derive from this base.
   Its destructor removes the registered name. World objects derive from c_reference_object,
   which uses these name methods with an out-of-line destructor. */
struct c_physlib_object_base : c_physlib_counted_object_base
{
	/* The default constructor leaves the reference count untouched. */
	c_physlib_object_base() {}
	c_physlib_object_base(unsigned short references) { reference_count = references; }

	virtual ~c_physlib_object_base()
	{
		if (size_and_flags & k_physlib_object_has_name_flag)
		{
			size_and_flags &= k_physlib_object_size_mask;
			set_name(0);
		}
	}

	/* Copy up to size bytes and return the full length. A missing name leaves the buffer alone and returns zero.
	   A name that fills the buffer has no terminator. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);

	/* Store a copy of the name, or remove the entry for a null name. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_physlib_base_type_descriptor; }
	virtual void add_referenced_object(dword unused) {}
};

#endif
