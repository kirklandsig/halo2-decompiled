#ifndef HAVOK_OBJECT_BASE_H
#define HAVOK_OBJECT_BASE_H

#include "base_definitions.h"
#include "globals.h"

class c_havok_type_descriptor;
extern c_havok_type_descriptor g_havok_base_type_descriptor;

/* An object with a reference count. The low 15 bits of size_and_flags are the size of its memory; the top bit is set
   while the object has a name in the registry of names. */
struct c_havok_counted_object_base
{
	virtual ~c_havok_counted_object_base() {}
	word size_and_flags;
	word reference_count;

	static __forceinline void __cdecl operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_havok_counted_object_base *)block)->size_and_flags, 0x10);
	}
};

/* Setting a null name removes the object from the name registry. */
struct c_havok_object_base : c_havok_counted_object_base
{
	c_havok_object_base() {}
	c_havok_object_base(unsigned short references) { reference_count = references; }

	virtual ~c_havok_object_base()
	{
		if (size_and_flags & 0x8000)
		{
			size_and_flags &= 0x7fff;
			set_name(0);
		}
	}

	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_havok_base_type_descriptor; }
	virtual void add_referenced_object(dword unused) {}
};

#endif
