// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating a box from its description.
#include "allocated_primitive_shapes.h"

// @retail 0x2fe270
box_2fe6d0 *__cdecl function_2fe270(radius_info_2de750 const &info)
{
	return new box_2fe6d0(info);
}
