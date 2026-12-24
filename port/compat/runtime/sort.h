/* Reproduce the same player order on every host. Up to eight
   entries use the selection sort from src/array_sort.cpp. Longer
   lists use a stable merge sort. Some game comparisons disagree with
   themselves, so element counts bound every loop. */

#define PORT_SORT_FEW 8
#define PORT_SORT_RUN 8
#define PORT_SORT_STACK 2048

typedef int (*port_compare)(const void *, const void *);

static void port_sort_swap(char *a, char *b, size_t size)
{
	while (size--) {
		char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

/* The first maximum wins a tie and moves to the end. */
static void port_sort_selection(char *base, size_t count, size_t size, port_compare compare)
{
	size_t i, last;
	for (; count > 1; count--) {
		last = 0;
		for (i = 1; i < count; i++)
			if (compare(base + i * size, base + last * size) > 0)
				last = i;
		if (last != count - 1)
			port_sort_swap(base + last * size, base + (count - 1) * size, size);
	}
}

static void port_sort_insertion(char *base, size_t count, size_t size, port_compare compare)
{
	size_t i, j;
	for (i = 1; i < count; i++)
		for (j = i; j > 0 && compare(base + (j - 1) * size, base + j * size) > 0; j--)
			port_sort_swap(base + (j - 1) * size, base + j * size, size);
}

/* Save the left half in scratch space. Compare the earlier entry
   first, even when the comparison never returns zero for ties. */
static void port_sort_merge(char *base, size_t count, size_t size, port_compare compare,
                            char *scratch)
{
	size_t half, left, right, out;
	if (count <= PORT_SORT_RUN) {
		port_sort_insertion(base, count, size, compare);
		return;
	}
	half = count / 2;
	port_sort_merge(base, half, size, compare, scratch);
	port_sort_merge(base + half * size, count - half, size, compare, scratch);
	memcpy(scratch, base, half * size);
	left = 0;
	right = half;
	/* While any left entries remain, output trails the unread right entries. */
	for (out = 0; left < half && right < count; out++) {
		if (compare(scratch + left * size, base + right * size) > 0)
			memcpy(base + out * size, base + right++ * size, size);
		else
			memcpy(base + out * size, scratch + left++ * size, size);
	}
	/* The remaining right entries are already in place. */
	memcpy(base + out * size, scratch + left * size, (half - left) * size);
}

void port_qsort(void *base, size_t count, size_t size, port_compare compare)
{
	char stack_scratch[PORT_SORT_STACK] __attribute__((aligned(16)));
	char *scratch = stack_scratch;
	char *block = NULL;
	if (count < 2 || !size)
		return;
#ifdef PORT_APP
	/* The comparator receives interior addresses from these two ranges. */
	PORT_APP_WORD(base);
	PORT_APP_WORD((size_t)base + count * size - 1);
#endif
	if (count <= PORT_SORT_FEW) {
		port_sort_selection((char *)base, count, size, compare);
		return;
	}
	if ((count / 2) * size > sizeof(stack_scratch)) {
		block = (char *)malloc((count / 2) * size + 16);
		if (!block) {
			port_sort_insertion((char *)base, count, size, compare);
			return;
		}
		scratch = (char *)(((size_t)block + 15) & ~(size_t)15);
	}
#ifdef PORT_APP
	PORT_APP_WORD(scratch);
	PORT_APP_WORD((size_t)scratch + (count / 2) * size - 1);
#endif
	port_sort_merge((char *)base, count, size, compare, scratch);
	free(block);
}
