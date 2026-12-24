// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"
#include "pair_query_2f4380.h"

struct s_2dae10
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// @retail 0x2dae10
void __cdecl function_2dae10(s_2dae10 *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x1a);
}

// @retail 0x2dae30 standard
void class_2fec10::function_2dae30(void const *a, void const *b, void const *input)
{
}
