/* Sorts arrays in place. The fixed-size sorts pass values to the comparison function.
   The general sort passes pointers to the elements. */

#ifndef ARRAY_SORT_H
#define ARRAY_SORT_H

#include "base_definitions.h"

/* compare(a, b, context) tells whether a goes after b. The caller supplies context. */
typedef bool (__stdcall *t_sort_4byte_compare_function)(long, long, const void *);
typedef bool (__stdcall *t_sort_2byte_compare_function)(word, word, const void *);

/* Both sorts use local arrays for temporary storage. The empty class keeps the unused
   object argument to match the original's code. */
class c_array_sorter
{
public:
	/* Sort 4-byte or 2-byte values in place using compare to order them.
	   Both sorts leave arrays of fewer than two values alone. */
	void sort_4byte(long *elements, unsigned long count, t_sort_4byte_compare_function compare,
		const void *context);
	void sort_2byte(word *elements, unsigned long count, t_sort_2byte_compare_function compare,
		const void *context);

	/* Selection sort for small partitions, including both lo and hi. */
	void shortsort_4byte(long *lo, long *hi, t_sort_4byte_compare_function compare, const void *context);
	void shortsort_2byte(word *lo, word *hi, t_sort_2byte_compare_function compare, const void *context);
};

/* Sorts an array of elements of element_size bytes. compare(a, b, context) tells whether a goes after b.
   Does nothing for fewer than two elements or a zero element size. Equal elements can change order. */
void __fastcall array_quicksort(
	void *elements, unsigned long count, unsigned long element_size,
	bool (__stdcall *compare)(const void *, const void *, const void *), const void *context);

#endif
