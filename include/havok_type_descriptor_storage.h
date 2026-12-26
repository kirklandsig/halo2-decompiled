/* The registry constructs each c_havok_type_descriptor in place at startup. */

#ifndef HAVOK_TYPE_DESCRIPTOR_STORAGE_H
#define HAVOK_TYPE_DESCRIPTOR_STORAGE_H

enum { k_havok_type_descriptor_size = 40 };

struct s_havok_type_descriptor_storage
{
	unsigned char opaque[k_havok_type_descriptor_size];
};

#endif
