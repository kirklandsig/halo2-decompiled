/* The game's qsort, the same on every host. Equal entries end in the order
   that the game's own quicksort gives them (array_quicksort in
   src/array_sort.cpp): the console library's is not decompiled, and this is
   the nearest to it. Some game comparisons disagree with themselves, so the
   ends of a part bound every loop. */

#define PORT_SORT_FEW 8
#define PORT_SORT_PARTS 30 /* the smaller part goes first, so this many wait at most */

typedef int (*port_compare)(const void *, const void *);

/* the entries from the one at LOW to the one at HIGH */
struct port_sort_part { char *low, *high; };

static void port_sort_swap(char *a, char *b, size_t size)
{
	while (size--) {
		char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

/* The first maximum wins a tie and moves to the end. */
static void port_sort_selection(struct port_sort_part part, size_t size, port_compare compare)
{
	char *last, *entry;
	for (; part.high > part.low; part.high -= size) {
		last = part.low;
		for (entry = part.low + size; entry <= part.high; entry += size)
			if (compare(entry, last) > 0)
				last = entry;
		port_sort_swap(last, part.high, size);
	}
}

/* The middle entry divides the others: it comes to its place, the smaller
   ones below it and the larger above. */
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
	lower->high = down - size;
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
	/* The comparator receives addresses between these two. */
	PORT_APP_WORD(base);
	PORT_APP_WORD((size_t)base + count * size - 1);
#endif
	for (;;) {
		if ((size_t)(part.high - part.low) / size < PORT_SORT_FEW)
			port_sort_selection(part, size, compare);
		else {
			port_sort_divide(part, size, compare, &lower, &upper);
			lower_waits = lower.high + size - 1 - lower.low >= upper.high - upper.low;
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
