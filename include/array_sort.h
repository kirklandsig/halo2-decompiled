/* ARRAY_SORT.H: the sorter of arrays of 4-byte and 2-byte values (src/array_sort.cpp).

   The sorter is an object without members. Retail passes each sort the address of a stack byte that neither the
   caller nor the sort reads or writes, and the sort keeps that argument although its body never uses it: the object
   pointer, handed on to the small-partition sort, whose own copy the whole-program build drops (its calls at 0x13de6c
   and 0x13dfbb push three arguments). */

#ifndef ARRAY_SORT_H
#define ARRAY_SORT_H

#include "base_definitions.h"

/* compare(a, b, context) says whether a goes after b */
typedef bool (__stdcall *t_sort_4byte_compare_function)(long, long, const void *);
typedef bool (__stdcall *t_sort_2byte_compare_function)(word, word, const void *);

class c_array_sorter
{
public:
	void sort_4byte(long *elements, unsigned long count, t_sort_4byte_compare_function compare, const void *context);
	void sort_2byte(word *elements, unsigned long count, t_sort_2byte_compare_function compare, const void *context);

	/* the selection sorts of the small partitions */
	void shortsort_4byte(long *lo, long *hi, t_sort_4byte_compare_function compare, const void *context);
	void shortsort_2byte(word *lo, word *hi, t_sort_2byte_compare_function compare, const void *context);
};

#endif
