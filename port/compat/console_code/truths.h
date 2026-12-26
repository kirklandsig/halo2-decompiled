/* port/compat/console_code/truths.h: which bytes of the made-up records are bools. The console reads a bool as it lies there,
   clang takes it for 0 or 1, and in the game it is; with another number there the two sides differ for no fault. */

static int apart_with(struct function const *f, struct trial const *input)
{
	unsigned kinds;
	return compare(f, &best.way, input, &kinds);
}

/* Whether the two sides agree when this byte of the input is a truth, false or true, and never when it is another number.
   (With a byte of a float they agree now and then, so there are many others.) */
static int is_truth(struct function const *f, struct trial *input, unsigned char *byte)
{
	static unsigned char const values[] = {0, 1, 2, 0x36, 0x55, 0x81, 0x99, 0xc4, 0xee, 0xff};
	const unsigned char was = *byte;
	unsigned i;
	int good = 1;
	for (i = 0; good && i < sizeof(values); i++)
	{
		*byte = values[i];
		good = (apart_with(f, input) == SAME) == (values[i] < 2);
	}
	*byte = was;
	return good;
}

/* whether the two sides agree when every byte of these words is a truth */
static int agree_on_truths(struct function const *f, struct trial const *input, int from, int to)
{
	static struct trial changed;
	int i;
	memcpy(&changed, input, trial_size());
	for (i = from; i < to; i++)
		if (shape.kind[i] == NUMBER)
			changed.words[i] &= 0x01010101;
	return apart_with(f, &changed) == SAME;
}

/* learns the byte that made this input's difference: the word by halves, then which of its four */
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
