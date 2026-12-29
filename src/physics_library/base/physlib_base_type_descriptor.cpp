// @flags /O2 /GL-
// The base type of world objects, shapes and constraints. Its descriptor has a name but no parent,
// callbacks or members.
#include "physlib_type_descriptor.h"
#include "physlib_base_type_descriptor.h"

char const *g_physlib_base_type_descriptor_name = "hkSerializable";
c_physlib_type_descriptor g_physlib_base_type_descriptor((long)g_physlib_base_type_descriptor_name, 0, 0, 0, 0, 0, 0,
	0);

// @retail 0x2d70e0
c_physlib_type_descriptor *__cdecl physlib_get_base_type_descriptor()
{
	return &g_physlib_base_type_descriptor;
}
