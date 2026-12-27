/* Generate the same input for the port and console functions and run either one.
   Each pointer argument and global variable gets a block of words. Pointers found
   inside those blocks get blocks of their own (learn.h).
   Part of test.c. */

enum { BLOCKS = 60, NUMBERS = 256 };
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
	unsigned char kind[BLOCKS * NUMBERS], to[BLOCKS * NUMBERS]; /* to: the block that a pointer points to */
	unsigned truths[BLOCKS * NUMBERS]; /* 1 in each byte that is a bool */
	int blocks;
} shape;
static int only_truths; /* restrict every byte of NUMBER words to 0 or 1 while trying calling conventions */

struct trial
{
	unsigned arguments[ARGUMENTS];
	unsigned words[BLOCKS * NUMBERS];
};
static size_t trial_size(void)
{
	return offsetof(struct trial, words) + sizeof(unsigned) * NUMBERS * (size_t)shape.blocks;
}

/* Each call works on a copy of the input ending at room_end. The memory beyond it
   is inaccessible, so an oversized count can cause a fault that learn.h can use. */
static struct trial *left;
static char *room_end;
static unsigned *block_at(int number) { return &left->words[number * NUMBERS]; }

static int make_room(void)
{
	enum { ROOM = 1 << 26, MIDDLE = ROOM / 2 };
	char *place = mmap(NULL, ROOM, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	const size_t size = (sizeof(struct trial) + 4095) & ~4095u;
	room_end = place + MIDDLE;
	return place != MAP_FAILED && !mprotect(room_end - size, size, PROT_READ | PROT_WRITE);
}

static unsigned long long state;
static unsigned next(void)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return (unsigned)(state >> 16);
}

/* Fill the block with floats in [-scale, scale). If directions is set, normalize each complete triple. */
static void make_numbers(unsigned *block, float scale, int directions)
{
	float number[NUMBERS];
	int i;
	for (i = 0; i < NUMBERS; i++)
		number[i] = scale * ((float)(next() & 0xffffff) / 8388608.0f - 1.0f);
	for (i = 0; directions && i + 2 < NUMBERS; i += 3)
	{
		float *v = &number[i], length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		v[0] /= length;
		v[1] /= length;
		v[2] /= length;
	}
	memcpy(block, number, sizeof(number));
}

/* The small whole number that takes the place of this word. It depends on nothing else, so making one word
   small leaves the others as they were. */
static unsigned small(unsigned word)
{
	return (word * 2654435761u >> 16) % 6;
}

/* The input with this number, repeatable for the same function, shape and only_truths setting.
   A float argument is a share of one, or in every other input a number from -64 to 64,
   for decibels, angles in degrees and speeds. */
static void make_input(struct function const *f, unsigned number, struct trial *t)
{
	int i, blocks = 0;
	left = (struct trial *)(room_end - trial_size());
	state = 88172645463325252ull + number * 0x9e3779b97f4a7c15ull;
	next();
	const float scale = next() & 1 ? 1.0f : 8.0f;
	const int directions = next() & 1;
	for (i = 0; f->arguments[i]; i++)
	{
		const char kind = f->arguments[i];
		const float share = (float)(next() & 0xffffff) / 16777216.0f, one = number & 1 ? share * 128.0f - 64.0f : share;
		if (kind == 'P')
			t->arguments[i] = (unsigned)block_at(blocks++);
		else if (kind == 'f')
			memcpy(&t->arguments[i], &one, 4);
		else
			t->arguments[i] = next() % (kind == 'b' ? 2 : 6);
	}
	for (i = 0; i < shape.blocks; i++)
		make_numbers(&t->words[i * NUMBERS], scale, directions);
	for (i = 0; i < shape.blocks * NUMBERS; i++)
		if (shape.kind[i] == WHOLE)
			t->words[i] = small(t->words[i]);
		else if (shape.kind[i] == POINTER)
			t->words[i] = (unsigned)block_at(shape.to[i]);
		else if (only_truths)
			t->words[i] &= 0x01010101;
		else
			t->words[i] &= ~(shape.truths[i] * 0xfeu);
}

/* ---- one side's run ---- */

/* Global blocks follow the pointer arguments' blocks. Copy them into the selected program
   before the call and back into the trial afterwards. */
static void copy_globals(struct function const *f, int console, int back)
{
	const int first = (int)strlen(f->arguments);
	int i, block = 0;
	for (i = 0; i < first; i++)
		block += f->arguments[i] == 'P';
	for (i = 0; i < f->global_count; i++, block++)
	{
		struct global const *global = &f->globals[i];
		void *place = (void *)(console ? global->console : global->port), *ours = block_at(block);
		memcpy(back ? ours : place, back ? place : ours, global->size);
	}
}

static unsigned result_of(struct function const *f, struct call const *call, int from_unit)
{
	const float number = from_unit ? (float)call->unit : call->vector;
	unsigned word;
	memcpy(&word, &number, 4);
	return f->result == 'f' ? word : f->result == 'b' ? call->whole & 0xff : f->result == 's' ? call->whole & 0xffff :
		f->result == 'i' ? call->whole : 0; /* (nothing, or a pointer whose value we ignore) */
}

/* A calling convention assigns each argument a location in where[].
   'S' means the stack, 'N' nowhere, as the console's linker leaves out what a function does not use,
   'X' through 'X' + 7 mean xmm0 through xmm7, and the other values are the integer register numbers from call.h. */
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
	const int most = f->convention == 'I' ? 2 : f->convention == 'E' ? 1 : 0;
	int i, registers = 0;
	for (i = 0; f->arguments[i]; i++)
		port_way.where[i] = f->arguments[i] == 'f' || registers == most ? 'S' : registers++ ? EDX : ECX;
	port_way.from_unit = 1;
}

/* Pass NULL for console to call the port, or a proposed calling convention to call the console.
   On success, left holds the updated input and *result holds the return word, or zero for pointers and void.
   Return 0 on a fault or timeout. */
static int run(struct function const *f, struct way const *console, struct trial const *input, unsigned *result)
{
	struct way const *way = console ? console : &port_way;
	static struct call call;
	int i, good;
	memcpy(left, input, trial_size());
	call.at = console ? (void *)f->console : f->port;
	call.count = 0;
	for (i = 0; i < REGISTERS; i++)
		call.registers[i] = (unsigned)room_end; /* dereferencing an unused register should fault */
	for (i = 0; i < VECTORS; i++)
		call.vectors[i] = NAN; /* and no number of an earlier call should stand in for a missing one */
	for (i = 0; f->arguments[i]; i++)
	{
		if (way->where[i] == 'N')
			continue;
		if (way->where[i] == 'S')
			call.stack[call.count++] = input->arguments[i];
		else if (way->where[i] >= 'X')
			memcpy(&call.vectors[way->where[i] - 'X'], &input->arguments[i], 4);
		else
			call.registers[way->where[i]] = input->arguments[i];
	}
	copy_globals(f, console != NULL, 0);
	good = calls(&call);
	copy_globals(f, console != NULL, 1);
	*result = result_of(f, &call, way->from_unit);
	return good;
}
