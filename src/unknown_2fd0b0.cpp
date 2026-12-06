// @flags /O2 /GL- /GX
// Havok (third-party physics library): making an object from the
// allocator's blocks with tag 0x22.
#include "tagged_objects_2e4ff0.h"
#include "allocated_hull_shape.h"

// @retail 0x2fd0b0
class_2fdcf0 *__cdecl function_2fd0b0(void const *source)
{
	return new class_2fdcf0(source);
}
