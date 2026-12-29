/* Defines the name and type methods of the world's default collision filter, and the description of its type.
   HAVOK_FILTER_METHODS in havok_virtual_methods.h declares the methods. The matching build leaves them out.
   They are those of every named object. The type's description is built when the program starts. It has no
   callbacks: the world makes the filter itself. It also has no type name and no items or members of its own.
   This header defines functions and a global variable, so it is included once in the program, by
   havok_default_filter_deletion.cpp. */

#ifndef HAVOK_FILTER_METHODS_H
#define HAVOK_FILTER_METHODS_H

#if GAME_BUILD

#include "havok_type_descriptor.h"

struct s_havok_filter_class;
extern s_havok_filter_class g_havok_filter_type;
#define k_havok_default_filter_description_bytes 1
c_havok_type_descriptor g_havok_default_filter_type(0, (long)&g_havok_filter_type, 0,
	k_havok_default_filter_description_bytes, 0, 0, 0, 0);

unsigned int c_havok_filter_reference_base::copy_name(char *buffer, unsigned int size)
{
	return ((c_havok_object_base *)(void *)this)->c_havok_object_base::copy_name(buffer, size);
}

void c_havok_filter_reference_base::set_name(char const *name)
{
	((c_havok_object_base *)(void *)this)->c_havok_object_base::set_name(name);
}

void *c_havok_filter_reference_base::get_type_descriptor()
{
	return &g_havok_default_filter_type;
}

#endif

#endif
