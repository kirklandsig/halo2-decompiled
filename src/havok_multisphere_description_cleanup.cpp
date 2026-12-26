// @flags /O2 /GL-
// The physics type system calls this function when it discards a sphere set description.
// The array releases its storage only if the description owns it.

#include "havok_multisphere_description_cleanup.h"

// @retail 0x2fc640
void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *description)
{
	description->release();
}
