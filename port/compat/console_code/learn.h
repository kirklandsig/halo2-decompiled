/* port/compat/console_code/learn.h: how it is learnt what a function's records hold. They can point to others and hold counts,
   and nothing says where. So the port's function is called, and where it faults the address tells: a word of the input a
   little below it is a pointer, and gets a block of its own. When no word is, or when the call goes round for ever, some
   word is a count or an index, and the words are searched by halves for the ones that must be small. When that is not it
   either, a record is longer than a block. */

enum { MOST_LEARNT = 60, FAR = 0x1000 };

static struct trial learning;

static int port_runs(struct function const *f, unsigned number)
{
	unsigned result;
	make_input(f, number, &learning);
	return run(f, NULL, &learning, &result);
}

/* the next word of the last input, from *at on, that the address of the fault can come from; 0 when there is none */
static int next_pointer(int *at)
{
	for (; *at < shape.blocks * NUMBERS; ++*at)
		if (shape.kind[*at] == NUMBER && fault_at - learning.words[*at] < FAR)
			return 1;
	return 0;
}

/* finds the word that the port's function took for a pointer, and gives it a block */
static int learn_pointer(struct function const *f, unsigned number)
{
	const unsigned was = fault_at;
	int at = 0;
	if (was == GOES_ROUND || shape.blocks == BLOCKS - 1)
		return 0;
	for (shape.blocks++; next_pointer(&at); at++)
	{
		shape.kind[at] = POINTER;
		shape.to[at] = (unsigned char)(shape.blocks - 1);
		if (port_runs(f, number) || fault_at != was)
			return 1;
		shape.kind[at] = NUMBER;
	}
	shape.blocks--;
	return 0;
}

/* whether the port's function comes back, or at least as far as a pointer that is not known yet */
static int gets_on(struct function const *f, unsigned number)
{
	int at = 0;
	return port_runs(f, number) || fault_at < FAR || (fault_at != GOES_ROUND && next_pointer(&at));
}

/* changes the kinds of these words, but for pointers, for the ones that are held, and holds what they were */
static void change(int from, int to, unsigned char *held)
{
	for (; from < to; from++)
	{
		const unsigned char kind = shape.kind[from];
		if (kind == POINTER)
			continue;
		shape.kind[from] = held[from];
		held[from] = kind;
	}
}

/* finds the words that have to be small for the function to get on: all of them, and then by halves those it can do without */
static int learn_whole_numbers(struct function const *f, unsigned number)
{
	static unsigned char held[BLOCKS * NUMBERS];
	const int count = shape.blocks * NUMBERS;
	int size, at, found = 0;
	memset(held, WHOLE, sizeof(held));
	change(0, count, held);
	if (!gets_on(f, number))
	{
		change(0, count, held);
		return 0;
	}
	for (size = count / 2; size; size /= 2)
		for (at = 0; at < count; at += size)
		{
			const int end = at + size < count ? at + size : count;
			if (!memchr(&shape.kind[at], WHOLE, (size_t)(end - at)))
				continue;
			change(at, end, held);
			if (!gets_on(f, number))
				change(at, end, held);
		}
	for (at = 0; at < count; at++)
		found += shape.kind[at] == WHOLE && held[at] == NUMBER;
	return found;
}

/* whether the function read past the last block, whose record is longer than others: it gets the room */
static int learn_length(void)
{
	const unsigned past = fault_at - (unsigned)room_end;
	if (past >= (BLOCKS - 1 - shape.blocks) * NUMBERS * sizeof(unsigned))
		return 0;
	shape.blocks += 1 + past / (NUMBERS * sizeof(unsigned));
	return 1;
}

/* learns one thing more from an input that the port's function did not come back from */
static int learn_one(struct function const *f, unsigned number)
{
	return learn_pointer(f, number) || learn_whole_numbers(f, number) || (!port_runs(f, number) && learn_length());
}

/* learns what the function's records hold, until the port's function comes back from the first inputs */
static int learn(struct function const *f)
{
	enum { INPUTS = 100 };
	unsigned number = 0;
	int learnt = 0, i;
	memset(&shape, 0, sizeof(shape));
	for (i = 0; f->arguments[i]; i++)
		shape.blocks += f->arguments[i] == 'P';
	shape.blocks += f->global_count;
	while (number < INPUTS)
		if (port_runs(f, number))
			number++;
		else if (learnt++ == MOST_LEARNT || !learn_one(f, number))
			return 0;
	return 1;
}
