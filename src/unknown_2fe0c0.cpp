// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating an object that holds two
// reference-counted objects from its description.
#include "paired_shape.h"
typedef c_pair_shape pair_2fe200;

// @retail 0x2fe0c0
pair_2fe200 *__cdecl function_2fe0c0(info_2fe200 const &info)
{
	return new pair_2fe200(info);
}
