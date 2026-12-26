/* Constraints and motion deactivators keep their names in the physics object registry. */

#ifndef HAVOK_NAMED_REFERENCE_H
#define HAVOK_NAMED_REFERENCE_H

#include "counted_reference_objects.h"
#include "reference_name_registry.h"

/* The registry owns the string and uses the object address as its key. */
class __declspec(novtable) c_havok_named_reference : public c_reference_object
{
public:
	/* Copy up to size bytes and return the full length. A missing name leaves the buffer alone and returns zero.
	   A name that fills the buffer has no terminator. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		if (size_and_flags & k_havok_object_has_name_flag)
			return g_havok_object_name_registry->copy_name((c_havok_object_base const *)this, buffer, size);
		return 0;
	}

	/* Store a copy of the name, or remove the entry for a null name. */
	virtual void set_name(char const *name)
	{
		g_havok_object_name_registry->set_name((c_havok_object_base const *)this, name);
		if (name)
			size_and_flags |= k_havok_object_has_name_flag;
		else
			size_and_flags &= k_havok_object_size_mask;
	}

	virtual void *get_type_descriptor() { return &g_havok_base_type_descriptor; }
	virtual void add_referenced_object(dword unused) {}
};

#endif
