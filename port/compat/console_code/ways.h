/* port/compat/console_code/ways.h: how the console's function takes its arguments. The console's linker hands them over in
   whatever registers suit a function's callers, so every way is tried, and the one that gives the port's results most often
   is right. */

enum { TRIES = 600, FIRST_TRIES = 50 };
enum { SAME, NEAR, OTHERWISE, NO_ANSWER }; /* NO_ANSWER: one of the two does not come back */

/* whether both words, as floats, are no numbers */
static int both_nan(unsigned a, unsigned b)
{
	return (a & 0x7fffffff) > 0x7f800000 && (b & 0x7fffffff) > 0x7f800000;
}

/* whether a word is a float of a size that the input can lead to; else it is a whole number, a bool or a pointer */
static int is_number(unsigned a)
{
	const unsigned size = a >> 23 & 0xff;
	return !(a << 1) || (size > 60 && size < 190);
}

static int near_word(unsigned a, unsigned b)
{
	float x, y;
	memcpy(&x, &a, 4);
	memcpy(&y, &b, 4);
	return is_number(a) && is_number(b) && fabsf(x - y) <= 1e-3f * (fabsf(x) + fabsf(y)) + 1e-4f;
}

static int show; /* so many differences are still to be told */

static void tell(int word, unsigned console, unsigned port)
{
	if (word < 0)
		printf("# result: ");
	else
		printf("# block %d, +0x%x: ", word / NUMBERS + 1, word % NUMBERS * 4);
	printf("the console %08x (%.9g), the port %08x (%.9g)\n", console, *(float const *)&console, port, *(float const *)&port);
}

/* One input on both sides. *kinds: a number that is another one for another answer. */
static int compare(struct function const *f, struct way const *console, struct trial const *input, unsigned *kinds)
{
	static struct trial ours;
	const int words = shape.blocks * NUMBERS;
	unsigned a, b;
	int i, worst = SAME;
	if (!run(f, NULL, input, &a))
		return NO_ANSWER;
	memcpy(&ours, left, trial_size());
	if (!run(f, console, input, &b))
		return NO_ANSWER;
	*kinds = a;
	for (i = -1; i < words; i++)
	{
		const unsigned x = i < 0 ? a : ours.words[i], y = i < 0 ? b : left->words[i];
		if (i >= 0 && x != input->words[i])
			*kinds = *kinds * 31 + x;
		/* (a whole number that comes back, a packed colour for one, has to be the same in every bit, also where its bits
		   would make a float that is no number) */
		if (x == y || ((i >= 0 || f->result == 'f') && both_nan(x, y)))
			continue;
		worst = worst == OTHERWISE || !near_word(x, y) ? OTHERWISE : NEAR;
		if (show > 0 && show--)
			tell(i, y, x);
	}
	return worst;
}

static struct
{
	struct way way;
	int score, variety, far, ways; /* (so many ways are as good) */
} best;

/* A way is given up at its fourth result that is not even near. Two arguments that changed places can give the right
   answer most of the time, a miss for a miss: so the best way is the one with the most equal results of all. */
static void score(struct function const *f, struct trial const *tests, struct way *console)
{
	int i;
	for (console->from_unit = 0; console->from_unit <= (f->result == 'f'); console->from_unit++)
	{
		int equal = 0, far = 0, variety = 0;
		unsigned last = 0, kinds = 0;
		for (i = 0; i < TRIES && far < 4 + i / FIRST_TRIES; i++)
		{
			const int apart = compare(f, console, (void *)((char *)tests + i * trial_size()), &kinds);
			equal += apart == SAME;
			far += apart >= OTHERWISE;
			variety += i && kinds != last;
			last = kinds;
		}
		if (i < TRIES || equal * 2 - far < best.score)
			continue;
		if (equal * 2 - far == best.score)
		{
			best.ways++;
			continue;
		}
		best.ways = 1;
		best.score = equal * 2 - far;
		best.variety = variety;
		best.far = far;
		best.way = *console;
	}
}

/* tries every way to hand over the arguments from number i on; taken has a bit for each register and vector that is used up */
static void try_ways(struct function const *f, struct trial const *tests, struct way *console, int i, unsigned taken,
	int on_stack)
{
	const char kind = f->arguments[i];
	const int first = kind == 'f' ? 8 : 0, count = kind == 'f' ? 4 : REGISTERS;
	int r;
	if (best.score == 2 * TRIES && best.ways > 1)
		return;
	if (!kind)
	{
		if (on_stack == f->on_stack || f->convention == 'A')
			score(f, tests, console);
		return;
	}
	if (on_stack < f->on_stack || f->convention == 'A')
	{
		console->where[i] = 'S';
		try_ways(f, tests, console, i + 1, taken, on_stack + 1);
	}
	for (r = 0; r < count; r++)
		if (!(taken >> (first + r) & 1))
		{
			console->where[i] = kind == 'f' ? 'X' + r : r;
			try_ways(f, tests, console, i + 1, taken | 1u << (first + r), on_stack);
		}
}

/* finds the way that the console's function is called */
static void find_way(struct function const *f)
{
	struct way console = {{0}, 0};
	struct trial *tests = malloc(TRIES * trial_size() + sizeof(struct trial));
	unsigned i;
	for (i = 0; i < TRIES; i++)
		make_input(f, i, (void *)((char *)tests + i * trial_size()));
	try_ways(f, tests, &console, 0, 0, 0);
	free(tests);
}
