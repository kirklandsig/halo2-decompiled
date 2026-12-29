/* Infer the layout of input records by retrying failed calls to the port.
   First look for the pointer that the failed address starts from. Then look for counts or indices
   that must stay small. Finally try extending the last block.
   Part of test.c. */

/* MOST_LEARNED limits how often learn may change the layout for one function.
   FAR limits how far beyond a pointer the failed address may lie. The game keeps its objects, actors and the like
   in tables. FAR covers the first few records of the largest.
   An address below NEAR_ZERO counts as near address 0. */
enum { MOST_LEARNED = 60, FAR = 0x4000, NEAR_ZERO = 0x1000 };

static struct trial learning;

static int port_runs(struct function const *f, unsigned number)
{
	unsigned result;
	make_input(f, number, &learning);
	return run(f, NULL, &learning, &result);
}

/* Whether the address at which the last call failed starts from this word: if one grows, so does the other.
   learning holds the input of that call. */
static int is_start_of_fault(struct function const *f, int at)
{
	enum { STEP = 0x10 };
	const unsigned was = fault_at, word = learning.words[at];
	unsigned result;
	learning.words[at] = word + STEP;
	const int moved = !run(f, NULL, &learning, &result) && fault_at - was == STEP;
	learning.words[at] = word;
	fault_at = was;
	return moved;
}

/* Starting at *at, find a new pointer candidate at the failed address or less than FAR bytes before it.
   Skip known pointers. Increasing the word must move the fault address by the same amount.
   Leave its index in *at and return 1, or return 0 if there is none. */
static int next_pointer(struct function const *f, int *at)
{
	for (; *at < shape.blocks * WORDS_PER_BLOCK; ++*at)
		if (shape.kind[*at] != POINTER && fault_at - learning.words[*at] < FAR && is_start_of_fault(f, *at))
			return 1;
	return 0;
}

/* Try giving each candidate enough new blocks to reach the failed address.
   Return 0 if the original call timed out or no change works.
   Keep the first change that lets the call finish or changes fault_at and return 1.
   A timeout on a retry also changes fault_at. */
static int learn_pointer(struct function const *f, unsigned number)
{
	const unsigned was = fault_at;
	const int before = shape.blocks;
	int at;
	if (was == CALL_TIMED_OUT)
		return 0;
	for (at = 0; next_pointer(f, &at); at++)
	{
		const unsigned char kind = shape.kind[at];
		const int after = before + 1 + (int)((was - learning.words[at]) / BYTES_PER_BLOCK);
		if (after >= BLOCKS)
			continue;
		shape.blocks = after;
		shape.kind[at] = POINTER;
		shape.to[at] = (unsigned char)before;
		if (port_runs(f, number) || fault_at != was)
			return 1;
		shape.kind[at] = kind;
		shape.blocks = before;
		port_runs(f, number);
	}
	return 0;
}

/* Count a successful call, a fault near address 0 or a fault with a possible pointer as progress. */
static int retry_makes_progress(struct function const *f, unsigned number)
{
	int at = 0;
	return port_runs(f, number) || fault_at < NEAR_ZERO || (fault_at != CALL_TIMED_OUT && next_pointer(f, &at));
}

/* Swap the kinds in [from, to) with their saved values in held. Leave pointers alone. */
static void swap_non_pointer_kinds(int from, int to, unsigned char *held)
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

/* Try small integers in every non-pointer word. Restore the original kinds in successively
   smaller groups wherever the call still makes progress. Return the number of new WHOLE words. */
static int learn_whole_numbers(struct function const *f, unsigned number)
{
	static unsigned char held[BLOCKS * WORDS_PER_BLOCK];
	const int count = shape.blocks * WORDS_PER_BLOCK;
	int size, at, found = 0;
	memset(held, WHOLE, sizeof(held));
	swap_non_pointer_kinds(0, count, held);
	if (!retry_makes_progress(f, number))
	{
		swap_non_pointer_kinds(0, count, held);
		return 0;
	}
	for (size = count / 2; size; size /= 2)
		for (at = 0; at < count; at += size)
		{
			const int end = at + size < count ? at + size : count;
			if (!memchr(&shape.kind[at], WHOLE, (size_t)(end - at)))
				continue;
			swap_non_pointer_kinds(at, end, held);
			if (!retry_makes_progress(f, number))
				swap_non_pointer_kinds(at, end, held);
		}
	for (at = 0; at < count; at++)
		found += shape.kind[at] == WHOLE && held[at] == NUMBER;
	return found;
}

/* Look for a single word that needs to be a small index. Making every word small
   can fail even when changing just one works. Return 1 and keep the change if
   the call finishes or faults at a different address. A timeout does not count.
   Return 0 if no change works. */
static int learn_index(struct function const *f, unsigned number)
{
	int at;
	if (port_runs(f, number) || fault_at == CALL_TIMED_OUT)
		return 0;
	const unsigned was = fault_at;
	for (at = 0; at < shape.blocks * WORDS_PER_BLOCK; at++)
	{
		const unsigned word = learning.words[at];
		unsigned result;
		if (shape.kind[at] != NUMBER)
			continue;
		learning.words[at] = small(word);
		const int ran = run(f, NULL, &learning, &result);
		learning.words[at] = word;
		if (ran || (fault_at != was && fault_at != CALL_TIMED_OUT))
		{
			shape.kind[at] = WHOLE;
			return 1;
		}
		fault_at = was;
	}
	return 0;
}

/* Add enough blocks to cover a fault just beyond the trial and return 1.
   The trial grows backward from room_end. Return 0 if the fault is outside
   the range the extra blocks can cover. */
static int learn_length(void)
{
	const unsigned past = fault_at - (unsigned)room_end;
	if (past >= (BLOCKS - 1 - shape.blocks) * BYTES_PER_BLOCK)
		return 0;
	shape.blocks += 1 + past / BYTES_PER_BLOCK;
	return 1;
}

/* Return 1 if we can improve the layout for this failed input. Keep the first change
   that works, trying a pointer, small integers, a single small index and a longer block in that order.
   Rerun the original case before testing its length because the count search can change fault_at. */
static int learn_one(struct function const *f, unsigned number)
{
	return learn_pointer(f, number) || learn_whole_numbers(f, number) || learn_index(f, number) ||
		(!port_runs(f, number) && learn_length());
}

/* Start with one block per pointer argument and global. Retry each failing input
   until it runs or the search fails. Return 1 after all INPUTS have run. */
static int learn(struct function const *f)
{
	enum { INPUTS = 100 };
	unsigned number = 0;
	int learned = 0;
	memset(&shape, 0, sizeof(shape));
	shape.blocks = pointer_argument_count(f) + f->global_count;
	while (number < INPUTS)
		if (port_runs(f, number))
			number++;
		else if (learned++ == MOST_LEARNED || !learn_one(f, number))
			return 0;
	return 1;
}
