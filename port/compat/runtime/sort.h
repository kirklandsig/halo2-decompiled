/* Implements the game's qsort on every host in the order of array_quicksort in src/base/array_sort.cpp.
   That order matters for ties in the lobby. Some game comparators give
   inconsistent results, so every scan stops at the partition boundary. */

#define PORT_SORT_SELECTION_LIMIT 8
#define PORT_SORT_PARTS 30 /* Sorting the smaller part first bounds the number waiting. */

typedef int (*port_compare)(const void *, const void *);

/* Both ends are inclusive. */
struct port_sort_part { char *low, *high; };

static void port_sort_swap(char *a, char *b, size_t size)
{
	while (size--) {
		char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

/* Sort the part by repeatedly moving its largest remaining entry
   to the end of the unsorted range. The first maximum wins a tie. */
static void port_sort_selection(struct port_sort_part part, size_t size, port_compare compare)
{
	char *maximum, *entry;
	for (; part.high > part.low; part.high -= size) {
		maximum = part.low;
		for (entry = part.low + size; entry <= part.high; entry += size)
			if (compare(entry, maximum) > 0)
				maximum = entry;
		port_sort_swap(maximum, part.high, size);
	}
}

/* Partitions the entries around the middle entry and returns the lower and upper parts for further sorting. */
static void port_sort_divide(struct port_sort_part part, size_t size, port_compare compare,
                             struct port_sort_part *lower, struct port_sort_part *upper)
{
	const size_t count = (size_t)(part.high - part.low) / size + 1;
	char *up = part.low, *down = part.high + size;
	port_sort_swap(part.low + count / 2 * size, part.low, size);
	for (;;) {
		do
			up += size;
		while (up <= part.high && compare(up, part.low) <= 0);
		do
			down -= size;
		while (down > part.low && compare(part.low, down) <= 0);
		if (down < up)
			break;
		port_sort_swap(up, down, size);
	}
	port_sort_swap(part.low, down, size);
	lower->low = part.low;
	/* An empty lower part needs no work, just like a single entry.
	   Keep its end at the first entry so it never points before the array. */
	lower->high = down == part.low ? part.low : down - size;
	upper->low = up;
	upper->high = part.high;
}

void port_qsort(void *base, size_t count, size_t size, port_compare compare)
{
	struct port_sort_part waiting[PORT_SORT_PARTS], part, lower, upper;
	int parts = 0, lower_waits;
	if (count < 2 || !size)
		return;
	part.low = (char *)base;
	part.high = part.low + (count - 1) * size;
#ifdef PORT_APP
	/* Check that every address passed to the game comparator fits in four bytes. */
	PORT_APP_WORD(base);
	PORT_APP_WORD((size_t)base + count * size - 1);
#endif
	for (;;) {
		/* Both ends are inclusive, so the distance is one less than the count. */
		if ((size_t)(part.high - part.low) / size < PORT_SORT_SELECTION_LIMIT)
			port_sort_selection(part, size, compare);
		else {
			port_sort_divide(part, size, compare, &lower, &upper);
			lower_waits = lower.high - lower.low >= upper.high - upper.low;
			waiting[parts] = lower_waits ? lower : upper;
			parts += waiting[parts].low < waiting[parts].high; /* (one entry alone is in its place) */
			part = lower_waits ? upper : lower;
			if (part.low < part.high)
				continue;
		}
		if (!parts)
			return;
		part = waiting[--parts];
	}
}
