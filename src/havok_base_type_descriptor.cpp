// @flags /O2 /GL-
// The shared serializable descriptor, initialized by retail 0x378aa0 using
// 0x2d9750 (eight machine-word arguments; first is the descriptor name).
#include "havok_type_descriptor.h"

char const *g_havok_base_type_descriptor_name = "hkSerializable";
c_havok_type_descriptor g_havok_base_type_descriptor((long)g_havok_base_type_descriptor_name, 0, 0, 0, 0, 0, 0, 0);

// Returns the type descriptor at the root of all described types.
// @retail 0x2d70e0
c_havok_type_descriptor *__cdecl havok_get_base_type_descriptor()
{
	return &g_havok_base_type_descriptor;
}
