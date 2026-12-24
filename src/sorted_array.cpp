// @flags /O2 /arch:SSE /Gr
/* SORTED_ARRAY.CPP: the binary search of the animation graph's sorted blocks.
   Retail passes every argument on the stack (ret 0xc) to all of its LTCG
   callers. */

#include "base_definitions.h"

/* an array of elements, each starting with its key, sorted by key */
struct s_sorted_array
{
	long count;
	byte *elements;
};

// Searches a sorted array by the integer key at the start of each element and returns the element or null.
// @retail 0x1dd560
void *__stdcall sorted_array_find_by_key(s_sorted_array *array, long key, long element_size)
{
	void *result = NULL;
	long lower = 0;
	long upper = array->count - 1;
	bool last = false;

	while (!result && !last && lower <= upper)
	{
		last = lower == upper;
		long middle = (lower + upper) >> 1;
		long *element = (long *)(array->elements + middle * element_size);

		if (*element == key)
			result = element;
		else if (*element > key)
			upper = middle - 1;
		else if (*element < key)
			lower = middle + 1;
	}
	return result;
}
