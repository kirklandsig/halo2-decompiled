// @flags /O2 /GL-
// The shared serializable descriptor, initialized by retail 0x378aa0 using
// 0x2d9750 (eight machine-word arguments; first is the descriptor name).
#include "eight_values_2d96c0.h"

char const *g_461de0 = "hkSerializable";
c_havok_type_descriptor g_480120((long)g_461de0, 0, 0, 0, 0, 0, 0, 0);

// Returns the type descriptor at the root of all described types.
// @retail 0x2d70e0
c_havok_type_descriptor *__cdecl havok_get_base_type_descriptor()
{
	return &g_480120;
}
