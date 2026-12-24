// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object of 0x260 bytes from
// its description, with a fixed size argument of 0x4f4c.
#include "world_3101c0.h"

typedef char assert_allocation_311140[sizeof(c_3101c0) == 0x260 ? 1 : -1];

// @retail 0x311140
c_3101c0 *__cdecl function_311140(s_3111d0 const &description)
{
	return new c_3101c0(description, 0x4f4c);
}
