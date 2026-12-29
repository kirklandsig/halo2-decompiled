/* Reference counts and names for physics objects, including the temporary capsule used in movement tests. */

#ifndef COUNTED_REFERENCE_OBJECTS_H
#define COUNTED_REFERENCE_OBJECTS_H

#include "physlib_shape_type_names.h"
#include "physlib_referenced_objects.h"
#include "physlib_query_transform.h"
#include "physlib_virtual_methods.h"
#include <xmmintrin.h>

enum
{
	k_physlib_reference_memory_tag = 0x10
};

/* The base of the reference counted objects in this file.
   The physics allocator records the block size in bytes. Each new object starts with one reference.
   c_physlib_counted_object_base in physlib_object_base.h has the same fields but leaves the count to the caller. */
class c_sized_reference
{
public:
	c_sized_reference() { reference_count = 1; }
	virtual ~c_sized_reference() {}
	word size_and_flags; /* low 15 bits give the size, high bit marks a registered name */
	word reference_count;

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, ((c_sized_reference *)block)->size_and_flags,
			k_physlib_reference_memory_tag);
	}
};

/* A reference counted object that can have a registered name.
   The destructor removes the name if bit 15 of size_and_flags marks a registered object.
   The name methods forward to c_physlib_object_base, which defines its destructor inline. */
class c_reference_object : public c_sized_reference
{
public:
	virtual ~c_reference_object();
	/* Copies up to size bytes and returns the full name length. A name that fills the buffer has no
	   terminator. An unnamed object returns zero and leaves the buffer untouched. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	/* Registers a copy of the object's name. A null name removes the entry. */
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	/* Ignores the request because this base has no additional references to report. */
	virtual void add_referenced_object(dword unused);
};

/* A shape carries a user value supplied by its owner. */
class c_valued_reference : public c_reference_object
{
public:
	c_valued_reference() : user_value(0) {}
	long user_value;
};

/* A capsule made on the stack for one contact test, for example whether a crouching biped has room to stand.
   The temporary capsule owns no extra storage. Its base destructor removes any registered name. */
class __declspec(align(16)) c_physlib_temporary_capsule : public c_valued_reference
{
public:

	/* Copies two four-component endpoints and replaces the fourth component of each with radius. */
	c_physlib_temporary_capsule(void const *first, void const *second, real radius);
	virtual ~c_physlib_temporary_capsule();
	real radius;
	/* Both endpoints store the radius in their last lane. */
	__m128 first_point;
	__m128 second_point;

	/* The queries of c_physics_capsule_shape, the capsule of the physics models. */
	PHYSLIB_TEMPORARY_CAPSULE_METHODS
};

#endif
