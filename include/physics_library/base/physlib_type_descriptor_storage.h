/* Raw storage for the type descriptors of six joints and the motion deactivator.
   At startup c_descriptor_registration in physlib_class_descriptors.cpp builds each descriptor
   in the storage its own source file reserves. It destroys the descriptor there at exit. */

#ifndef PHYSLIB_TYPE_DESCRIPTOR_STORAGE_H
#define PHYSLIB_TYPE_DESCRIPTOR_STORAGE_H

enum { k_physlib_type_descriptor_size = 40 };

struct s_physlib_type_descriptor_storage
{
	unsigned char opaque[k_physlib_type_descriptor_size];
};

#endif
