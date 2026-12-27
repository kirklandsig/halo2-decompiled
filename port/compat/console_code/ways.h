/* Infer how a console function receives arguments and returns a float.
   Try register and stack assignments against the port's results. Keep the
   highest-scoring assignment and count ties until two assignments have
   perfect scores. Then the search can stop.
   Part of test.c. */

enum { TRIES = 600, FIRST_TRIES = 50 };
enum { SAME, NEAR, OTHERWISE, NO_ANSWER }; /* NO_ANSWER: one of the two does not come back */

/* whether both words, as floats, are NaN */
static int both_nan(unsigned a, unsigned b)
{
	return (a & 0x7fffffff) > 0x7f800000 && (b & 0x7fffffff) > 0x7f800000;
}

/* Accept zero and plausible float exponents for the approximate comparison in near_word. */
static int has_plausible_float_exponent_or_zero(unsigned a)
{
	const unsigned exponent = a >> 23 & 0xff;
	return !(a << 1) || (exponent > 60 && exponent < 190);
}

static int near_word(unsigned a, unsigned b)
{
	float x, y;
	memcpy(&x, &a, 4);
	memcpy(&y, &b, 4);
	return has_plausible_float_exponent_or_zero(a) && has_plausible_float_exponent_or_zero(b) &&
		fabsf(x - y) <= 1e-3f * (fabsf(x) + fabsf(y)) + 1e-4f;
}

static int show; /* so many differences are still to be told */

static void tell(int word, unsigned console, unsigned port)
{
	if (word < 0)
		printf("# result: ");
	else
		printf("# block %d, +0x%x: ", word / NUMBERS + 1, word % NUMBERS * 4);
	printf("the console %08x (%.9g), the port %08x (%.9g)\n",
		console, *(float const *)&console, port, *(float const *)&port);
}

/* Compare the return word and every block word. Return the worst difference, or NO_ANSWER
   if either call fails. On success, *kinds hashes the port's return word and changed words. */
static int compare(struct function const *f, struct way const *console, struct trial const *input, unsigned *kinds)
{
	static struct trial ours;
	const int words = shape.blocks * NUMBERS;
	unsigned a, b;
	int i, worst = SAME;
	if (!run(f, NULL, input, &a))
		return NO_ANSWER;
	memcpy(&ours, working_trial, trial_size());
	if (!run(f, console, input, &b))
		return NO_ANSWER;
	*kinds = a;
	for (i = -1; i < words; i++)
	{
		const unsigned x = i < 0 ? a : ours.words[i], y = i < 0 ? b : working_trial->words[i];
		if (i >= 0 && x != input->words[i])
			*kinds = *kinds * 31 + x;
		/* Two NaNs count as equal in memory or in a float result. An integer result
		   can be a packed colour whose bits happen to look like a NaN. */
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
	int score, variety, far, ways; /* variety counts changes between successive hashes. ways counts ties. */
} best;

/* Scores a possible way of calling the console function against the port's results and keeps the best so far.
   Exact matches count twice as much as large differences or failed calls cost. The limit on misses rises
   as the trials proceed. Only assignments that finish all the trials can win. */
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
		const int candidate_score = equal * 2 - far;
		if (i < TRIES || candidate_score < best.score)
			continue;
		if (candidate_score == best.score)
		{
			best.ways++;
			continue;
		}
		best.ways = 1;
		best.score = candidate_score;
		best.variety = variety;
		best.far = far;
		best.way = *console;
	}
}

/* Tries ways of passing the arguments from i onward in registers or on the stack.
   The bits of taken mark the integer and vector registers already in use. */
static void try_ways(struct function const *f, struct trial const *tests, struct way *console, int i, unsigned taken,
	int on_stack)
{
	const char kind = f->arguments[i];
	enum { FIRST_VECTOR_BIT = 8 };
	const int first = kind == 'f' ? FIRST_VECTOR_BIT : 0;
	const int count = kind == 'f' ? VECTOR_REGISTERS : REGISTERS;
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
		console->where[i] = STACK_ARGUMENT;
		try_ways(f, tests, console, i + 1, taken, on_stack + 1);
	}
	for (r = 0; r < count; r++)
		if (!(taken >> (first + r) & 1))
		{
			console->where[i] = kind == 'f' ? FIRST_VECTOR_REGISTER + r : r;
			try_ways(f, tests, console, i + 1, taken | 1u << (first + r), on_stack);
		}
}

/* Try calling conventions on the same set of inputs and record the best score in best.
   The caller checks for a positive score and uses best.ways to detect a tie. */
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
