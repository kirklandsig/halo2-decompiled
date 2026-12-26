// @flags /O2 /Gr

// Construct array elements in order, advancing by the byte size supplied by the caller.
#include "array_construction.h"

// @retail 0x20670
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor)
{
	while (--count >= 0)
	{
		constructor(array);
		array = (char *)array + size;
	}
}
