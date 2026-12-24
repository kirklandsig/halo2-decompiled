// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.

#include "empty_pair_agent.h"
#include <stddef.h>

// Startup at 0x379060 constructs the sentinel returned by this getter.
typedef char assert_empty_agent_size[(sizeof(object_4805a4) == 0xc &&
	offsetof(holder_301a50, field_8) == 8) ? 1 : -1];
object_4805a4 g_4805a4;

// @retail 0x301a40
object_4805a4 *__cdecl function_301a40()
{
    return &g_4805a4;
}
