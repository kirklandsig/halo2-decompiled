// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object holding an empty
// array that does not own its storage.
#include "array_owner_2dc150.h"

// @retail 0x2dc150
array_owner_2dc150 *__cdecl function_2dc150()
{
	return new array_owner_2dc150();
}
