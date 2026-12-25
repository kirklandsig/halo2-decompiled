/* The sorter of arrays of 4-byte and 2-byte values (src/array_sort.cpp). It has no members: it is a class
   only to match the original's code, which passes an object that nothing uses. */

#ifndef ARRAY_SORT_H
#define ARRAY_SORT_H

#include "base_definitions.h"

/* compare(a, b, context) tells whether a goes after b; context is what the caller of the sort gave */
typedef bool (__stdcall *t_sort_4byte_compare_function)(long, long, const void *);
typedef bool (__stdcall *t_sort_2byte_compare_function)(word, word, const void *);

class c_array_sorter
{
public:
	void sort_4byte(long *elements, unsigned long count, t_sort_4byte_compare_function compare, const void *context);
	void sort_2byte(word *elements, unsigned long count, t_sort_2byte_compare_function compare, const void *context);

	/* the selection sorts of the small partitions, from lo to hi inclusive */
	void shortsort_4byte(long *lo, long *hi, t_sort_4byte_compare_function compare, const void *context);
	void shortsort_2byte(word *lo, word *hi, t_sort_2byte_compare_function compare, const void *context);
};

/* Sorts an array of elements of element_size bytes. compare(a, b, context) tells whether a goes after b.
   The order of equal elements is not kept. */
void __fastcall array_quicksort(
	void *elements, unsigned long count, unsigned long element_size,
	bool (__stdcall *compare)(const void *, const void *, const void *), const void *context);

#endif
