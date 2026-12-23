// @flags /O2 /GL- /GX
// /GX as for 0x2dc190 and 0x2dc1c0: retail lays out this factory (49 bytes),
// the deleting destructor 0x2dc190 (40) and the destructor 0x2dc1c0 (92) back
// to back, as one object, and 0x2dc190 calls 0x2dc1c0 instead of inlining it,
// the shape /GX gives here. The factory's code is the same either way.
// Havok (third-party physics library): creates an object holding an empty
// array that does not own its storage.
#include "array_owner_2dc150.h"

// @retail 0x2dc150
array_owner_2dc150 *__cdecl function_2dc150()
{
#if GAME_BUILD
	// Without the parentheses: a newer compiler clears the whole object for `T()`, and with it the block's size,
	// which operator new has just stored. Retail keeps the size (0x2dc150 stores 0x14), and the release needs it.
	return new array_owner_2dc150;
#else
	return new array_owner_2dc150();
#endif
}
