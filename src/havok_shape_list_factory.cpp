// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new object over two lists of
// shapes (0x2fc390).
#include "physics_shape_list.h"

// The descriptor returns the shared reference header at the start of the shape.
// @retail 0x2fde40
referenced_2d88a0 *__cdecl function_2fde40(lists_2fc200 const *lists)
{
	return (referenced_2d88a0 *)new c_physics_shape_list(lists);
}
