// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object of 0xa0 bytes from
// its description.
#include "rigid_body_311ba0.h"

typedef char assert_allocation_3112e0[sizeof(c_311ba0) == 0xa0 ? 1 : -1];

// @retail 0x3112e0
c_311ba0 *__cdecl function_3112e0(const s_311340 *description)
{
	return new c_311ba0(description);
}
