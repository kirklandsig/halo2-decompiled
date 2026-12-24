// @flags /O2 /arch:SSE /Gr
/* The binary search by which the animation code finds entries in the sorted tables of an animation graph. */

#include "base_definitions.h"

/* an array of elements, each starting with its key, in ascending order of the keys */
struct s_sorted_array
{
	long count;
	byte *elements;
};

// Returns the element with this key, or NULL. element_size is in bytes.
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
