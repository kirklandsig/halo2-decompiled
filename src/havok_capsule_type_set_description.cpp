// @flags /O2 /GL-
// Havok (third-party physics library): setting a capsule from a description. It is one of the callbacks in
// g_havok_capsule_callback_table.
#include "havok_capsule_description.h"
#include <xmmintrin.h>
#include "havok_capsule_type_set_description.h"

// Sets the user value and both end points. The radius goes only into the fourth term of each end point, not
// into the shape's own radius.
// @retail 0x2df300
void __cdecl havok_capsule_type_set_description(c_havok_capsule_description_view *capsule, s_havok_capsule_values const *description)
{
	capsule->havok_capsule_set_description(description);
}
