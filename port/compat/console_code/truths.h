/* Find likely bool fields in generated inputs. Clang assumes a bool holds 0 or 1,
   while the console reads the stored byte. Other values can cause spurious differences. */

static int compare_with_best_way(struct function const *f, struct trial const *input)
{
	unsigned kinds;
	return compare(f, &best.way, input, &kinds);
}

/* Treat a byte as a bool only if both sides agree for 0 and 1 and fail to agree
   for every other value tried. Several samples help rule out bytes of a float. */
static int is_truth(struct function const *f, struct trial *input, unsigned char *byte)
{
	static unsigned char const values[] = {0, 1, 2, 0x36, 0x55, 0x81, 0x99, 0xc4, 0xee, 0xff};
	const unsigned char was = *byte;
	unsigned i;
	int good = 1;
	for (i = 0; good && i < sizeof(values); i++)
	{
		*byte = values[i];
		good = (compare_with_best_way(f, input) == SAME) == (values[i] < 2);
	}
	*byte = was;
	return good;
}

/* Test whether the results agree after limiting each byte of NUMBER words in [from, to) to 0 or 1. */
static int agree_on_truths(struct function const *f, struct trial const *input, int from, int to)
{
	static struct trial changed;
	int i;
	memcpy(&changed, input, trial_size());
	for (i = from; i < to; i++)
		if (shape.kind[i] == NUMBER)
			changed.words[i] &= BOOL_BYTE_MASK;
	return compare_with_best_way(f, &changed) == SAME;
}

/* Halve the search range until one word remains. Test its four bytes and mark
   the first likely bool in shape.truths. Return 0 if the search fails. */
static int learn_truth(struct function const *f, struct trial *input)
{
	int from = 0, to = shape.blocks * NUMBERS, byte;
	if (!agree_on_truths(f, input, from, to))
		return 0;
	while (to - from > 1)
	{
		const int middle = (from + to) / 2;
		if (agree_on_truths(f, input, from, middle))
			to = middle;
		else if (agree_on_truths(f, input, middle, to))
			from = middle;
		else
			return 0;
	}
	for (byte = 0; byte < 4; byte++)
		if (is_truth(f, input, (unsigned char *)&input->words[from] + byte))
		{
			shape.truths[from] |= 1u << 8 * byte;
			return 1;
		}
	return 0;
}
