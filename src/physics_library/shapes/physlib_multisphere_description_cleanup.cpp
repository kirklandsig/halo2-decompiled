// @flags /O2 /GL-
// Release the sphere array's storage only if the description owns it.
// The physics type system calls this function when it discards a sphere set description.

#include "physlib_multisphere_description_cleanup.h"

// @retail 0x2fc640
void __cdecl physlib_multisphere_type_release_description(c_physlib_multisphere_array_owner *description)
{
	description->release();
}
