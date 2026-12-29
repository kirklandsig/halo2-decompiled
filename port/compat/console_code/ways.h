/* Infer how a console function receives arguments and returns a float.
   Try register and stack assignments against the port's results. Keep the
   assignment with the highest positive score and the next highest positive score.
   A zero means no positive score for that place. The search stops once both
   scores are perfect. Start at find_way.
   compare runs both functions on one input and tells how far apart their results are.
   truths.h and test.c use it too.
   Part of test.c. */

enum { TRIES = 600, FIRST_MISSES = 6, TRIES_PER_MISS = 6 };
/* NO_ANSWER: the console's function does not come back; NO_INPUT: the port's does not, so the input is no use */
enum { SAME, NEAR, OTHERWISE, NO_ANSWER, NO_INPUT };

/* whether both words, as floats, are NaN */
static int both_nan(unsigned a, unsigned b)
{
	return (a & 0x7fffffff) > 0x7f800000 && (b & 0x7fffffff) > 0x7f800000;
}

/* Accept zero and plausible float exponents for the approximate comparison in near_word. */
static int has_plausible_float_exponent_or_zero(unsigned a)
{
	enum { EXPONENT_LOWER_BOUND = 60, EXPONENT_UPPER_BOUND = 190 };
	const unsigned exponent = a >> 23 & 0xff;
	return !(a << 1) || (exponent > EXPONENT_LOWER_BOUND && exponent < EXPONENT_UPPER_BOUND);
}

static int near_word(unsigned a, unsigned b)
{
	const float relative_tolerance = 1e-3f, absolute_tolerance = 1e-4f;
	float x, y;
	memcpy(&x, &a, 4);
	memcpy(&y, &b, 4);
	return has_plausible_float_exponent_or_zero(a) && has_plausible_float_exponent_or_zero(b) &&
		fabsf(x - y) <= relative_tolerance * (fabsf(x) + fabsf(y)) + absolute_tolerance;
}

static int show; /* so many differences are still to be told */

/* Print the start of a line, a word's one-based block number and its byte offset within the block. */
static void tell_block_position(char const *line_start, int word)
{
	printf("%sblock %d, +0x%x: ", line_start, word / WORDS_PER_BLOCK + 1, word % WORDS_PER_BLOCK * 4);
}

static void tell(int word, unsigned console, unsigned port)
{
	if (word < 0)
		printf("# result: ");
	else
		tell_block_position("# ", word);
	printf("the console %08x (%.9g), the port %08x (%.9g)\n",
		console, *(float const *)&console, port, *(float const *)&port);
}

/* Compare the return word and every block word. Return the worst difference, or NO_INPUT
   or NO_ANSWER if a call fails. On success, *kinds hashes the port's return word and changed words. */
static int compare(struct function const *f, struct way const *console, struct trial const *input, unsigned *kinds)
{
	static struct trial ours;
	const int words = shape.blocks * WORDS_PER_BLOCK;
	unsigned port_result, console_result;
	int i, worst = SAME;
	if (!run(f, NULL, input, &port_result))
		return NO_INPUT;
	memcpy(&ours, working_trial, trial_size());
	if (!run(f, console, input, &console_result))
		return NO_ANSWER;
	*kinds = port_result;
	for (i = -1; i < words; i++)
	{
		const unsigned port_word = i < 0 ? port_result : ours.words[i];
		const unsigned console_word = i < 0 ? console_result : working_trial->words[i];
		if (i >= 0 && port_word != input->words[i])
			*kinds = *kinds * 31 + port_word;
		/* Two NaNs count as equal in memory or in a float result. An integer result
		   can be a packed color whose bits happen to look like a NaN. */
		if (port_word == console_word || ((i >= 0 || f->result == 'f') && both_nan(port_word, console_word)))
			continue;
		worst = worst == OTHERWISE || !near_word(port_word, console_word) ? OTHERWISE : NEAR;
		if (show > 0 && show--)
			tell(i, console_word, port_word);
	}
	return worst;
}

static struct
{
	struct way way;
	int score, variety, far; /* variety counts changes between successive hashes */
	int next;                /* the runner-up's score, or zero if no other score is positive */
} best;

/* Locate a trial in the packed array. Each trial stores only the blocks in the learned layout. */
static struct trial *trial_at(struct trial *tests, unsigned index)
{
	return (struct trial *)((char *)tests + index * trial_size());
}

/* Score a possible way of calling the console function against the port's results and keep the best so far.
   An exact match earns two points. A close match earns none. A large difference
   or a failed console call costs one point. Skip inputs on which the port fails.
   The limit on misses rises as the trials proceed. Only assignments that finish
   all the trials can win. */
static void score(struct function const *f, struct trial *tests, struct way *console)
{
	int i;
	for (console->from_unit = 0; console->from_unit <= (f->result == 'f'); console->from_unit++)
	{
		int equal = 0, far = 0, variety = 0, have_last = 0;
		unsigned last = 0, kinds = 0;
		for (i = 0; i < TRIES && far < FIRST_MISSES + i / TRIES_PER_MISS; i++)
		{
			const int apart = compare(f, console, trial_at(tests, i), &kinds);
			if (apart == NO_INPUT)
				continue;
			equal += apart == SAME;
			far += apart >= OTHERWISE;
			if (apart == NO_ANSWER)
				continue;
			variety += have_last && kinds != last;
			have_last = 1;
			last = kinds;
		}
		const int candidate_score = equal * 2 - far;
		if (i < TRIES)
			continue;
		if (candidate_score <= best.score)
		{
			if (candidate_score > best.next)
				best.next = candidate_score;
			continue;
		}
		best.next = best.score;
		best.score = candidate_score;
		best.variety = variety;
		best.far = far;
		best.way = *console;
	}
}

/* Is an argument omitted after the last one passed on the stack? A function that leaves stack cleanup to the caller
   cannot tell whether that argument was passed on the stack. */
static int leaves_out_the_end(struct way const *way, int count)
{
	while (count && way->where[count - 1] != STACK_ARGUMENT)
		if (way->where[--count] == LEFT_OUT)
			return 1;
	return 0;
}

/* What stays the same during one search by try_ways.
   The first search must use all allowed registers and may leave out spare arguments.
   The fallback search may use any registers but must pass every argument. */
struct search
{
	struct function const *f;
	struct trial *tests;
	unsigned allowed_registers;
	int all_used;
};

/* Try each allowed way to pass or omit the arguments from i onward.
   The bits of taken mark the integer and vector registers already in use.
   on_stack counts the arguments assigned to stack slots. spare is the number
   of arguments the search may still leave out. */
static void try_ways(struct search const *s, struct way *console, int i, unsigned taken, int on_stack, int spare)
{
	struct function const *f = s->f;
	const char kind = f->arguments[i];
	enum { FIRST_VECTOR_BIT = 8 };
	const int first = kind == 'f' ? FIRST_VECTOR_BIT : 0;
	const int count = kind == 'f' ? VECTOR_REGISTERS : REGISTERS;
	int r;
	if (best.next == 2 * TRIES)
		return;
	if (!kind)
	{
		if ((f->convention == 'A' ? !leaves_out_the_end(console, i) : on_stack == f->on_stack) &&
			(!s->all_used || taken == s->allowed_registers))
			score(f, s->tests, console);
		return;
	}
	if (on_stack < f->on_stack || f->convention == 'A')
	{
		console->where[i] = STACK_ARGUMENT;
		try_ways(s, console, i + 1, taken, on_stack + 1, spare);
	}
	for (r = 0; r < count; r++)
		if ((s->allowed_registers & ~taken) >> (first + r) & 1)
		{
			console->where[i] = kind == 'f' ? FIRST_VECTOR_REGISTER + r : r;
			try_ways(s, console, i + 1, taken | 1u << (first + r), on_stack, spare);
		}
	if (spare > 0)
	{
		console->where[i] = LEFT_OUT;
		try_ways(s, console, i + 1, taken, on_stack, spare - 1);
	}
}

/* Try calling conventions on the same set of inputs and record the best score in best: first with the
   registers that the function's code reads, then, if none of those ways fits, with any.
   The caller checks for a positive score. is_doubtful in test.c compares it with the runner-up's. */
static void find_way(struct function const *f)
{
	struct way console = {{0}, 0};
	struct trial *tests = malloc(TRIES * trial_size() + sizeof(struct trial));
	struct search s = {f, tests, f->registers, 1};
	unsigned i;
	for (i = 0; i < TRIES; i++)
		make_input(f, i, trial_at(tests, i));
	try_ways(&s, &console, 0, 0, 0, (int)strlen(f->arguments) - f->on_stack - __builtin_popcount(f->registers));
	if (best.score <= 0)
	{
		s.allowed_registers = ~0u;
		s.all_used = 0;
		try_ways(&s, &console, 0, 0, 0, 0);
	}
	free(tests);
}
