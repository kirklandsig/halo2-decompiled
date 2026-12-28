// @flags /O2 /arch:SSE /Gr
/* Sorts arrays in place and searches sorted arrays by key. Start with array_quicksort and
   binary_search_elements for elements of any size. Both have versions for 4-byte values,
   and quicksort also has one for 2-byte values. The sorts stack pending partitions instead of recursing. */

#include "base_definitions.h"
#include "array_sort.h"

typedef bool (__stdcall *t_compare_function)(const void *, const void *, const void *);
typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
typedef long (__stdcall *t_bsearch_4byte_compare_function)(long, long, const void *);

/* Partitions of up to 8 elements go to a selection sort. The smaller part is always sorted first, so 30 stack
   entries are enough. */
enum
{
	k_sort_selection_cutoff = 8,
	k_sort_stack_size = 30
};

// Swaps two elements, four bytes at a time if swap_dwords is set.
#define SWAP_ELEMENTS(element_a, element_b, element_size, swap_dwords) \
{ \
	if (swap_dwords) \
	{ \
		int remaining = (element_size) >> 2; \
		long *first = (long *)(element_a); \
		long *second = (long *)(element_b); \
		do \
		{ \
			long second_value = *second; \
			long first_value = *first; \
			*first = second_value; \
			first++; \
			*second = first_value; \
			second++; \
			remaining--; \
		} \
		while (remaining > 0); \
	} \
	else \
	{ \
		int remaining = (element_size); \
		char *first = (element_a); \
		char *second = (element_b); \
		do \
		{ \
			char second_value = *second; \
			char first_value = *first; \
			*first = second_value; \
			first++; \
			*second = first_value; \
			second++; \
			remaining--; \
		} \
		while (remaining > 0); \
	} \
}

void sort_shortsort(char *lo, char *hi, unsigned int element_size, bool swap_dwords,
	t_compare_function compare, const void *context);

/* Sorts an array of elements of element_size bytes. compare(a, b, context) tells whether a goes after b. The
   order of equal elements is not kept. */
// @retail 0x13da70
void array_quicksort(void *elements, unsigned long count, unsigned long element_size,
	t_compare_function compare, const void *context)
{
	char *lo_stack[k_sort_stack_size];
	char *hi_stack[k_sort_stack_size];
	long stack_index;

	if (count < 2 || element_size == 0)
	{
		return;
	}

	stack_index = 0;
	bool swap_dwords = !(element_size & 3) && !((long)elements & 3);
	char *lo = (char *)elements;
	char *hi = (char *)elements + (count - 1) * element_size;

	for (;;)
	{
		unsigned long size = (unsigned long)(hi - lo) / element_size + 1;
		if (size <= k_sort_selection_cutoff)
		{
			sort_shortsort(lo, hi, element_size, swap_dwords, compare, context);
		}
		else
		{
			// Move the middle element to lo to use as the pivot.
			char *middle = lo + (size / 2) * element_size;
			SWAP_ELEMENTS(middle, lo, element_size, swap_dwords);

			// Scan inward from both ends and swap elements on the wrong side of the pivot.
			char *lo_scan = lo;
			char *hi_scan = hi + element_size;
			for (;;)
			{
				do
				{
					lo_scan += element_size;
				}
				while (lo_scan <= hi && !compare(lo_scan, lo, context));

				do
				{
					hi_scan -= element_size;
				}
				while (hi_scan > lo && !compare(lo, hi_scan, context));

				if (hi_scan < lo_scan)
				{
					break;
				}

				SWAP_ELEMENTS(lo_scan, hi_scan, element_size, swap_dwords);
			}

			// Place the pivot at hi_scan. Any elements between the scans equal the pivot.
			SWAP_ELEMENTS(lo, hi_scan, element_size, swap_dwords);

			// Stack the larger partition and continue with the smaller one. The spans are in bytes. The left one
			// ends at hi_scan - 1, just before the pivot.
			if (hi_scan - 1 - lo >= hi - lo_scan)
			{
				if (lo + element_size < hi_scan)
				{
					lo_stack[stack_index] = lo;
					hi_stack[stack_index] = hi_scan - element_size;
					stack_index++;
				}
				if (lo_scan < hi)
				{
					lo = lo_scan;
					continue;
				}
			}
			else
			{
				if (lo_scan < hi)
				{
					lo_stack[stack_index] = lo_scan;
					hi_stack[stack_index] = hi;
					stack_index++;
				}
				if (lo + element_size < hi_scan)
				{
					hi = hi_scan - element_size;
					continue;
				}
			}
		}

		stack_index--;
		if (stack_index < 0)
		{
			break;
		}
		lo = lo_stack[stack_index];
		hi = hi_stack[stack_index];
	}
}

// Sorts the small partition from lo through hi, including both endpoints.
// Selection sort moves the largest remaining element to the end until only one is left.
// @retail 0x13dcd0
void sort_shortsort(char *lo, char *hi, unsigned int element_size, bool swap_dwords,
	t_compare_function compare, const void *context)
{
	while (hi > lo)
	{
		char *max = lo;
		char *element = lo + element_size;
		while (element <= hi)
		{
			max = compare(element, max, context) ? element : max;
			element += element_size;
		}

		if (swap_dwords)
		{
			SWAP_ELEMENTS(max, hi, element_size, true);
		}
		else
		{
			SWAP_ELEMENTS(max, hi, element_size, false);
		}

		hi -= element_size;
	}
}

/* Returns the index of a key in a sorted array of 4-byte values, or NONE. compare(key, element, context) is
   positive when the key lies after the element and 0 when they are equal. */
// @retail 0x13dd70
long binary_search_4byte(long key, const long *base, long count, t_bsearch_4byte_compare_function compare, const long *context)
{
	const long *start = base;
	while (count != 0)
	{
		const long *middle = start + (count >> 1);
		long result = compare(key, *middle, context);
		if (result == 0)
		{
			return middle - base;
		}
		if (result > 0)
		{
			start = middle + 1;
			// With an even count the upper half has one fewer element after excluding middle.
			count--;
		}
		count >>= 1;
	}
	return NONE;
}

// Returns the index of a key in a sorted array of elements of element_size bytes, or NONE.
// compare(key, element, context) takes pointers to the key and the array element. It is positive when the key
// lies after the element and 0 when they are equal.
// @retail 0x13ddd0
long binary_search_elements(const void *key, const void *base, long count, long element_size,
	t_bsearch_compare_function compare, const void *context)
{
	const char *start = (const char *)base;
	while (count != 0)
	{
		const char *middle = start + (count >> 1) * element_size;
		long result = compare(key, middle, context);
		if (result == 0)
		{
			return (middle - (const char *)base) / element_size;
		}
		if (result > 0)
		{
			start = middle + element_size;
			// With an even count the upper half has one fewer element after excluding middle.
			count--;
		}
		count >>= 1;
	}
	return NONE;
}

// Sorts a small partition for sort_4byte by moving the largest remaining value to the end until one is left.
// @retail 0x13e0e0
void c_array_sorter::shortsort_4byte(long *lo, long *hi, t_sort_4byte_compare_function compare, const void *context)
{
	while (hi > lo)
	{
		long *max = lo;
		for (long *element = lo + 1; element <= hi; element++)
		{
			if (compare(*element, *max, context))
			{
				max = element;
			}
		}

		long swap = *max;
		*max = *hi;
		*hi = swap;

		hi--;
	}
}

// Sorts an array of 4-byte values in place. It partitions the array as array_quicksort does but passes
// the values directly to compare.
// @retail 0x13de30
void c_array_sorter::sort_4byte(long *elements, unsigned long count, t_sort_4byte_compare_function compare, const void *context)
{
	long *lo_stack[k_sort_stack_size];
	long *hi_stack[k_sort_stack_size];
	long stack_index;

	if (count < 2)
	{
		return;
	}

	stack_index = 0;
	long *lo = elements;
	long *hi = elements + (count - 1);

	for (;;)
	{
		unsigned long size = (hi - lo) + 1;
		if (size <= k_sort_selection_cutoff)
		{
			shortsort_4byte(lo, hi, compare, context);
		}
		else
		{
			// Move the middle element to lo to use as the pivot.
			long *middle = lo + (size / 2);
			long swap = *middle;
			*middle = *lo;
			*lo = swap;

			// Scan inward from both ends and swap elements on the wrong side of the pivot.
			long *lo_scan = lo;
			long *hi_scan = hi + 1;
			for (;;)
			{
				do
				{
					lo_scan++;
				}
				while (lo_scan <= hi && !compare(*lo_scan, *lo, context));

				do
				{
					hi_scan--;
				}
				while (hi_scan > lo && !compare(*lo, *hi_scan, context));

				if (hi_scan < lo_scan)
				{
					break;
				}

				swap = *lo_scan;
				*lo_scan = *hi_scan;
				*hi_scan = swap;
			}

			// Place the pivot between the two partitions.
			swap = *lo;
			*lo = *hi_scan;
			*hi_scan = swap;

			// Stack the larger sub-partition and continue with the smaller one.
			if (hi_scan - 1 - lo >= hi - lo_scan)
			{
				if (lo + 1 < hi_scan)
				{
					lo_stack[stack_index] = lo;
					hi_stack[stack_index] = hi_scan - 1;
					stack_index++;
				}
				if (lo_scan < hi)
				{
					lo = lo_scan;
					continue;
				}
			}
			else
			{
				if (lo_scan < hi)
				{
					lo_stack[stack_index] = lo_scan;
					hi_stack[stack_index] = hi;
					stack_index++;
				}
				if (lo + 1 < hi_scan)
				{
					hi = hi_scan - 1;
					continue;
				}
			}
		}

		stack_index--;
		if (stack_index < 0)
		{
			break;
		}
		lo = lo_stack[stack_index];
		hi = hi_stack[stack_index];
	}
}

// Sorts a small partition for sort_2byte by moving the largest remaining value to the end until one is left.
// @retail 0x13e140
void c_array_sorter::shortsort_2byte(word *lo, word *hi, t_sort_2byte_compare_function compare, const void *context)
{
	while (hi > lo)
	{
		word *max = lo;
		for (word *element = lo + 1; element <= hi; element++)
		{
			if (compare(*element, *max, context))
			{
				max = element;
			}
		}

		word swap = *max;
		*max = *hi;
		*hi = swap;

		hi--;
	}
}

// Sorts an array of 2-byte values in place. It partitions the array as array_quicksort does but passes
// the values directly to compare.
// @retail 0x13df80
void c_array_sorter::sort_2byte(word *elements, unsigned long count, t_sort_2byte_compare_function compare, const void *context)
{
	word *lo_stack[k_sort_stack_size];
	word *hi_stack[k_sort_stack_size];
	long stack_index;

	if (count < 2)
	{
		return;
	}

	stack_index = 0;
	word *lo = elements;
	word *hi = elements + (count - 1);

	for (;;)
	{
		unsigned long size = (hi - lo) + 1;
		if (size <= k_sort_selection_cutoff)
		{
			shortsort_2byte(lo, hi, compare, context);
		}
		else
		{
			// Move the middle element to lo to use as the pivot.
			word *middle = lo + (size / 2);
			word swap = *middle;
			*middle = *lo;
			*lo = swap;

			// Scan inward from both ends and swap elements on the wrong side of the pivot.
			word *lo_scan = lo;
			word *hi_scan = hi + 1;
			for (;;)
			{
				do
				{
					lo_scan++;
				}
				while (lo_scan <= hi && !compare(*lo_scan, *lo, context));

				do
				{
					hi_scan--;
				}
				while (hi_scan > lo && !compare(*lo, *hi_scan, context));

				if (hi_scan < lo_scan)
				{
					break;
				}

				swap = *lo_scan;
				*lo_scan = *hi_scan;
				*hi_scan = swap;
			}

			// Place the pivot between the two partitions.
			swap = *lo;
			*lo = *hi_scan;
			*hi_scan = swap;

			// Stack the larger sub-partition and continue with the smaller one.
			if (hi_scan - 1 - lo >= hi - lo_scan)
			{
				if (lo + 1 < hi_scan)
				{
					lo_stack[stack_index] = lo;
					hi_stack[stack_index] = hi_scan - 1;
					stack_index++;
				}
				if (lo_scan < hi)
				{
					lo = lo_scan;
					continue;
				}
			}
			else
			{
				if (lo_scan < hi)
				{
					lo_stack[stack_index] = lo_scan;
					hi_stack[stack_index] = hi;
					stack_index++;
				}
				if (lo + 1 < hi_scan)
				{
					hi = hi_scan - 1;
					continue;
				}
			}
		}

		stack_index--;
		if (stack_index < 0)
		{
			break;
		}
		lo = lo_stack[stack_index];
		hi = hi_stack[stack_index];
	}
}
