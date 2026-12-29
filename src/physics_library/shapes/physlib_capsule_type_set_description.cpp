// @flags /O2 /GL-
// Setting a capsule from a description. It is one of the callbacks in g_physlib_capsule_callback_table.
#include "physlib_capsule_description.h"
#include <xmmintrin.h>
#include "physlib_capsule_type_set_description.h"

// Sets the user value and both end points. The radius goes only into the fourth term of each end point, not
// into the shape's own radius.
// @retail 0x2df300
void __cdecl physlib_capsule_type_set_description(c_physlib_capsule_description_view *capsule, s_physlib_capsule_values const *description)
{
	capsule->physlib_capsule_set_description(description);
}
