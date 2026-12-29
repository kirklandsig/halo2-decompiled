/* Generate the same input for the port and console functions and run either one.
   Start at make_input to see how a trial is built and at run to see how it is used.
   find_port_way determines where the port expects its arguments.
   Each pointer argument and global variable gets a block of words. Pointers found
   inside those blocks get blocks of their own (learn.h).
   Part of test.c. */

enum { SMALL_INTEGER_LIMIT = 6 };
enum { BLOCKS = 60, WORDS_PER_BLOCK = 256, BYTES_PER_BLOCK = WORDS_PER_BLOCK * sizeof(unsigned) };
enum { PAGE_BYTES = 4096, PAGE_OFFSET_MASK = PAGE_BYTES - 1 };
enum { BOOL_BYTE_MASK = 0x01010101 };  /* low bit of each byte */
enum { NUMBER, WHOLE, POINTER }; /* what a word of a block is; WHOLE: a small whole number */

struct global { unsigned console, port, size; };

/* Argument and result codes are P for pointer, f for float, b for bool or byte,
   s for short and i for other integers. A void result has code v. */
struct function
{
	char const *name;
	void *port;
	unsigned console;
	char const *arguments; /* implicit pointers first, then arguments in source order */
	char result;
	char convention;       /* the port's: I fastcall, G stdcall, E thiscall, A cdecl */
	int on_stack;          /* how many the console's function takes off the stack */
	unsigned registers;    /* those that it reads before it writes them (registers.py) */
	struct global const *globals; /* the game's variables that it or what it calls uses */
	int global_count;
};

/* what is known of the blocks, for each word */
static struct
{
	unsigned char kind[BLOCKS * WORDS_PER_BLOCK];
	unsigned char to[BLOCKS * WORDS_PER_BLOCK]; /* The block that a pointer points to. */
	unsigned truths[BLOCKS * WORDS_PER_BLOCK]; /* 1 in each byte that is a bool */
	int blocks;
} shape;
static int only_truths; /* restrict every byte of NUMBER words to 0 or 1 while trying calling conventions */

struct trial
{
	unsigned arguments[ARGUMENTS];
	unsigned words[BLOCKS * WORDS_PER_BLOCK];
};
static size_t trial_size(void)
{
	return offsetof(struct trial, words) + BYTES_PER_BLOCK * (size_t)shape.blocks;
}

/* Each call works on a copy of the input ending at room_end. The memory beyond it
   is inaccessible, so an oversized count can cause a fault that learn.h can use. */
static struct trial *working_trial;
static char *room_end;
static unsigned *block_at(int number) { return &working_trial->words[number * WORDS_PER_BLOCK]; }

static int make_room(void)
{
	/* Closed memory lies on both sides of the trial, 32 MB above it, so that also a count that is far too large ends in it. */
	enum { ROOM = 1 << 26, MIDDLE = ROOM / 2 };
	char *place = mmap(NULL, ROOM, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	const size_t size = (sizeof(struct trial) + PAGE_OFFSET_MASK) & ~(size_t)PAGE_OFFSET_MASK;
	if (place == MAP_FAILED)
		return 0;
	room_end = place + MIDDLE;
	return !mprotect(room_end - size, size, PROT_READ | PROT_WRITE);
}

static unsigned long long state;
static unsigned next(void)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return (unsigned)(state >> 16);
}

/* Use the low 24 bits for a uniformly spaced fraction in [0, 1). */
static float random_fraction(void)
{
	enum { FRACTION_STEPS = 1 << 24 };
	return (float)(next() & (FRACTION_STEPS - 1)) / FRACTION_STEPS;
}

/* Fill the block with floats in [-scale, scale). If directions is set, normalize each complete triple. */
static void make_numbers(unsigned *block, float scale, int directions)
{
	float number[WORDS_PER_BLOCK];
	int i;
	for (i = 0; i < WORDS_PER_BLOCK; i++)
		number[i] = scale * (2.0f * random_fraction() - 1.0f);
	for (i = 0; directions && i + 2 < WORDS_PER_BLOCK; i += 3)
	{
		float *v = &number[i], length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		v[0] /= length;
		v[1] /= length;
		v[2] /= length;
	}
	memcpy(block, number, sizeof(number));
}

/* Return the small whole number that takes the place of this word. It depends on nothing else,
   so making one word small leaves the others as they were. */
static unsigned small(unsigned word)
{
	return (word * 2654435761u >> 16) % SMALL_INTEGER_LIMIT;
}

/* Fill t with the numbered input. Its pointers refer to the working copy that run
   fills before each call. The same number gives the same input for the same
   function, shape and only_truths setting.
   Float arguments range from 0 up to 1 on even inputs and from -64 up to 64
   on odd inputs. Both ranges exclude the upper end. The wider range covers
   decibels, angles in degrees and speeds. */
static void make_input(struct function const *f, unsigned number, struct trial *t)
{
	int i, blocks = 0;
	working_trial = (struct trial *)(room_end - trial_size());
	state = 88172645463325252ull + number * 0x9e3779b97f4a7c15ull;
	next();
	const float scale = next() & 1 ? 1.0f : 8.0f;
	const int directions = next() & 1;
	for (i = 0; f->arguments[i]; i++)
	{
		const char kind = f->arguments[i];
		/* Draw a fraction for every argument, even when it goes unused.
		   Pointers and floats take one draw. Integer arguments take a second draw below. */
		const float share = random_fraction();
		const float one = number & 1 ? share * 128.0f - 64.0f : share;
		if (kind == 'P')
			t->arguments[i] = (unsigned)block_at(blocks++);
		else if (kind == 'f')
			memcpy(&t->arguments[i], &one, 4);
		else
			t->arguments[i] = next() % (kind == 'b' ? 2 : SMALL_INTEGER_LIMIT);
	}
	for (i = 0; i < shape.blocks; i++)
		make_numbers(&t->words[i * WORDS_PER_BLOCK], scale, directions);
	for (i = 0; i < shape.blocks * WORDS_PER_BLOCK; i++)
		if (shape.kind[i] == WHOLE)
			t->words[i] = small(t->words[i]);
		else if (shape.kind[i] == POINTER)
			t->words[i] = (unsigned)block_at(shape.to[i]);
		else if (only_truths)
			t->words[i] &= BOOL_BYTE_MASK;
		else
			t->words[i] &= ~(shape.truths[i] * 0xfeu);
}

/* ---- one side's run ---- */

/* Count the leading blocks reserved for pointer arguments. */
static int pointer_argument_count(struct function const *f)
{
	int count = 0;
	for (int i = 0; f->arguments[i]; i++)
		count += f->arguments[i] == 'P';
	return count;
}

/* Copy the global variables between the trial and the selected program.
   Before the call, pass zero for back to copy them into the program.
   After the call, pass one to copy them back into the trial.
   The global blocks follow the pointer arguments' blocks. */
static void copy_globals(struct function const *f, int console, int back)
{
	int i, block = pointer_argument_count(f);
	for (i = 0; i < f->global_count; i++, block++)
	{
		struct global const *global = &f->globals[i];
		void *place = (void *)(console ? global->console : global->port), *ours = block_at(block);
		memcpy(back ? ours : place, back ? place : ours, global->size);
	}
}

/* Return the bits to compare, keeping only the part written for the declared result type.
   If from_unit is set, take a float from the x87 stack instead of xmm0. */
static unsigned result_of(struct function const *f, struct call const *call, int from_unit)
{
	switch (f->result)
	{
	case 'f':
	{
		const float number = from_unit ? (float)call->unit : call->vector;
		unsigned word;
		memcpy(&word, &number, sizeof(word));
		return word;
	}
	case 'b':
		return call->whole & 0xff;
	case 's':
		return call->whole & 0xffff;
	case 'i':
		return call->whole;
	default:
		return 0; /* Ignore pointer and void results. */
	}
}

/* A calling convention assigns each argument a location in where[].
   'S' means the stack and 'N' nowhere, as the console's linker leaves out what a function does not use.
   'X' through 'X' + 7 mean xmm0 through xmm7, and the other values are the integer register numbers from call.h. */
enum { STACK_ARGUMENT = 'S', LEFT_OUT = 'N', FIRST_VECTOR_REGISTER = 'X' };

struct way
{
	unsigned char where[ARGUMENTS + 1];
	int from_unit; /* a float comes back on the float unit, and not in xmm0 */
};

/* On the port, fastcall puts the first two non-float arguments in ecx and edx.
   Thiscall puts the object pointer in ecx. All remaining arguments go on the stack. */
static struct way port_way;
static void find_port_way(struct function const *f)
{
	static const unsigned char registers[] = {ECX, EDX};
	const int limit = f->convention == 'I' ? 2 : f->convention == 'E' ? 1 : 0;
	int used = 0;
	for (int i = 0; f->arguments[i]; i++)
	{
		if (f->arguments[i] == 'f' || used == limit)
			port_way.where[i] = STACK_ARGUMENT;
		else
			port_way.where[i] = registers[used++];
	}
	port_way.from_unit = 1;
}

/* Run one function on a copy of the input. Return 1 if the call finishes normally
   or 0 on a fault or timeout.
   Pass NULL for console to call the port, or a proposed calling convention to call the console.
   On success, working_trial holds the updated input and *result holds the return word, or zero for pointers and void. */
static int run(struct function const *f, struct way const *console, struct trial const *input, unsigned *result)
{
	struct way const *way = console ? console : &port_way;
	static struct call call;
	int i, good;
	memcpy(working_trial, input, trial_size());
	call.at = console ? (void *)f->console : f->port;
	call.count = 0;
	for (i = 0; i < REGISTERS; i++)
		call.registers[i] = (unsigned)room_end; /* dereferencing an unused register should fault */
	for (i = 0; i < VECTOR_REGISTERS; i++)
		call.vectors[i] = NAN; /* a number of an earlier call should not stand in for a missing one */
	for (i = 0; f->arguments[i]; i++)
	{
		if (way->where[i] == LEFT_OUT)
			continue;
		if (way->where[i] == STACK_ARGUMENT)
			call.stack[call.count++] = input->arguments[i];
		else if (way->where[i] >= FIRST_VECTOR_REGISTER)
			memcpy(&call.vectors[way->where[i] - FIRST_VECTOR_REGISTER], &input->arguments[i], 4);
		else
			call.registers[way->where[i]] = input->arguments[i];
	}
	copy_globals(f, console != NULL, 0);
	good = calls(&call);
	copy_globals(f, console != NULL, 1);
	*result = result_of(f, &call, way->from_unit);
	return good;
}
