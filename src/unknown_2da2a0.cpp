// @flags /O2 /GL-
// Havok (third-party physics library): creates an object with no fields of
// its own.
#include "havok_services_2da2a0.h"

// @retail 0x2da2a0
empty_2da2a0 *__cdecl function_2da2a0()
{
#if GAME_BUILD
	// Without the parentheses: a newer compiler clears the whole object for `T()`, and with it the block's size,
	// which operator new has just stored. Retail keeps the size (0x2da2a0 stores 8), and the release needs it.
	return new empty_2da2a0;
#else
	return new empty_2da2a0();
#endif
}
