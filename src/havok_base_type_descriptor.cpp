// @flags /O2 /GL-
// Havok's hkSerializable descriptor has a name but no parent, callbacks or members.
// World objects, shapes and constraints use it as their base descriptor.
#include "havok_type_descriptor.h"
#include "havok_base_type_descriptor.h"

char const *g_havok_base_type_descriptor_name = "hkSerializable";
c_havok_type_descriptor g_havok_base_type_descriptor((long)g_havok_base_type_descriptor_name, 0, 0, 0, 0, 0, 0, 0);

// @retail 0x2d70e0
c_havok_type_descriptor *__cdecl havok_get_base_type_descriptor()
{
	return &g_havok_base_type_descriptor;
}
