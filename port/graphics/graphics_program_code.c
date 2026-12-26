/* port/graphics/graphics_program_code.c: a vertex program's plan in rows as machine code.

   The loops of graphics_program_rows.c go through the plan at every block: each step's operation chosen by a switch, each
   part by a test of its mask, each operand by its place, its sign flipped by a sign that is mostly 0, and the step's
   constant written into four shared rows for the step to read back. None of that changes until another program is loaded,
   so the writer for the host's processor (vertex_code_x86.h, vertex_code_arm64.h) writes, once a program, the host's own
   instructions for the plan with all of it decided, as graphics_combiners.c does for the pixel stage.

   The code is kept by the program's words (from its start to its last step), with what the plan says of the program beside
   it, so a program the game loads again is found and neither planned nor written again (map C loads about 80 programs a
   frame, a few dozen different ones). When the memory or the table is full both start again from nothing. On another
   processor, where the host gives no memory to run, or for a step the writer does not take, the loops run.

   HALO2_PORT_VERTEX_CODE: unset or 1, the code runs; 0, the loops; check, both from the same rows, every part a vertex's
   result reads compared bit for bit, a difference counted and noted. */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_program_internal.h"

static int port_row_code_asked = -1;        /* HALO2_PORT_VERTEX_CODE (port_row_code_mode); -1 not read yet */
/* blocks run by the code, programs written, found again, refused, and with the check blocks compared and different */
enum { PORT_CODE_RUN, PORT_CODE_WRITTEN, PORT_CODE_FOUND, PORT_CODE_REFUSED, PORT_CODE_COMPARED, PORT_CODE_DIFFERENT };
static unsigned long port_row_code_counted[6];
/* the blocks whose result may not be the loops' (port_row_code_run) */
static unsigned long port_row_code_again;

int port_row_code_mode(void)
{
	if (port_row_code_asked < 0)
	{
		char const *asked = getenv("HALO2_PORT_VERTEX_CODE");
		port_row_code_asked = !asked ? 1 : !strcmp(asked, "check") ? 2 : strcmp(asked, "0") != 0;
	}
	return port_row_code_asked;
}

int port_program_code_choose(int mode)
{
	int const before = port_row_code_mode();
	port_row_code_asked = mode;
	port_program_rows_forget();
	return before;
}

void port_program_code_counts(unsigned long counts[6])
{
	memcpy(counts, port_row_code_counted, sizeof(port_row_code_counted));
}

unsigned long port_program_code_again_count(void)
{
	return port_row_code_again;
}

void port_row_code_compared(int different)
{
	port_row_code_counted[PORT_CODE_COMPARED]++;
	if (different)
	{
		port_row_code_counted[PORT_CODE_DIFFERENT]++;
		port_graphics_note("graphics: vertex code check: a block run by the program's code and by the loops differed");
	}
}

/* a program's code, called with the rows of the block's first group of vertices and the number of groups */
typedef void port_row_code_entry(__m128 *group, int groups);
static port_row_code_entry *port_row_code;  /* the selected program's (port_row_code_find) */

#if defined(__aarch64__)
#define PORT_ROW_CODE_ARM64 1
#endif
#if defined(__i386__) || defined(PORT_ROW_CODE_ARM64)
#if defined(__APPLE__) && defined(PORT_ROW_CODE_ARM64)
#include "../macos/graphics/vertex_pages.h"
#define PORT_ROW_CODE_PAGES(bytes) port_row_code_pages(bytes)
#define PORT_ROW_CODE_PAGES_RUN port_row_code_pages_run
#else
#include "../runtime/host_memory.h"
/* (the name is the mapping's in the Linux process's map, for a profile) */
#define PORT_ROW_CODE_PAGES(bytes) port_host_code_pages(bytes, "port vertex code")
#define PORT_ROW_CODE_PAGES_RUN port_host_code_pages_run
#endif

/* ---- the programs kept ---- */

#define PORT_ROW_CODE_BYTES (2u << 20)      /* the mapping: each program's words and code in turn */
#define PORT_ROW_CODE_MOST 512u             /* programs kept */
#define PORT_ROW_CODE_SLOTS 1024u           /* the table's places, a power of two above it */
/* more bytes than any one step's code takes, and than what goes before and after the steps takes together (on x86, whose
   writer does not look at its room, under 650 and under 300) */
#ifdef PORT_ROW_CODE_ARM64
#define PORT_ROW_CODE_STEP 4096u
#else
#define PORT_ROW_CODE_STEP 1024u
#endif

struct port_row_kept
{
	DWORD hash, count;                      /* the words' hash; the steps */
	DWORD const *words;                     /* the program's words, in the mapping */
	port_row_code_entry *code;              /* NULL: refused */
	struct port_row_shape shape;
};
static struct port_row_kept port_row_kept[PORT_ROW_CODE_MOST];
static unsigned short port_row_kept_at[PORT_ROW_CODE_SLOTS];   /* one more than the program's number; 0 none */
static unsigned port_row_kept_count;
static unsigned char *port_row_code_memory, *port_row_code_next;
static int port_row_code_failed;            /* the host gives no memory to run: the loops run every program from then on */

#ifdef PORT_ROW_CODE_ARM64
#include "vertex_code_arm64.h"
#else
#include "vertex_code_x86.h"
#endif

static void port_row_kept_forget(void)
{
	memset(port_row_kept_at, 0, sizeof(port_row_kept_at));
	port_row_kept_count = 0;
	port_row_code_next = port_row_code_memory;
}

/* the kept program of these words, or NULL; *slot: its place in the table, or where it would go */
static struct port_row_kept *port_row_kept_find(DWORD const *words, DWORD count, DWORD hash, unsigned *slot)
{
	unsigned at;
	for (at = hash & (PORT_ROW_CODE_SLOTS - 1); port_row_kept_at[at]; at = (at + 1) & (PORT_ROW_CODE_SLOTS - 1))
	{
		struct port_row_kept *kept = &port_row_kept[port_row_kept_at[at] - 1];
		if (kept->hash == hash && kept->count == count && !memcmp(kept->words, words, 16 * (size_t)count))
			return kept;
	}
	*slot = at;
	return NULL;
}

/* the program's words, then the plan's code, at port_row_code_next; a program the writer refuses has no code */
static void port_row_kept_write(struct port_row_kept *kept, DWORD const *words, unsigned char const *end)
{
	unsigned char *code_end;
	kept->words = (DWORD const *)(void const *)port_row_code_next;
	memcpy(port_row_code_next, words, 16 * (size_t)kept->count);
	port_row_code_next += 16 * (size_t)kept->count;
	if (port_row_code_write(port_row_code_next, (size_t)(end - port_row_code_next), (int)kept->count, &code_end))
	{
		kept->code = (port_row_code_entry *)(void *)port_row_code_next;
		port_row_code_next = (unsigned char *)(((uintptr_t)code_end + 63) & ~(uintptr_t)63);
		port_row_code_counted[PORT_CODE_WRITTEN]++;
	}
	else
	{
		kept->code = NULL;
		port_row_code_counted[PORT_CODE_REFUSED]++;
	}
}

/* the selected program planned, written and kept in the table's place SLOT; NULL where the host gives no memory to run */
static struct port_row_kept *port_row_kept_make(DWORD const *words, DWORD count, DWORD hash, unsigned slot)
{
	size_t const room = 16 * (size_t)count + PORT_ROW_CODE_STEP * ((size_t)count + 1);
	struct port_row_kept *kept;
	unsigned char *at;
	if (!port_row_code_memory)
		port_row_code_memory = port_row_code_next = PORT_ROW_CODE_PAGES(PORT_ROW_CODE_BYTES);
	if (!port_row_code_memory)
		return NULL;
	if (port_row_kept_count == PORT_ROW_CODE_MOST ||
		(size_t)(port_row_code_memory + PORT_ROW_CODE_BYTES - port_row_code_next) < room)
	{
		/* full: from nothing again (no code is running) */
		port_row_kept_forget();
		slot = hash & (PORT_ROW_CODE_SLOTS - 1);
	}
	port_program_plan_rows();
	/* the pages it goes into may be written now, and run after it (only this thread runs the code) */
	at = port_row_code_next;
	if (PORT_ROW_CODE_PAGES_RUN(at, room, 0))
		return NULL;
	kept = &port_row_kept[port_row_kept_count++];
	port_row_kept_at[slot] = (unsigned short)port_row_kept_count;
	kept->hash = hash;
	kept->count = count;
	kept->shape = port_row_shape;
	port_row_kept_write(kept, words, at + room);
	return PORT_ROW_CODE_PAGES_RUN(at, room, 1) ? NULL : kept;
}

int port_row_code_find(void)
{
	DWORD const count = port_program_blocks.steps, *words = port_program_memory[port_program_blocks.start];
	DWORD hash = count * 0x9e3779b1u, i;
	struct port_row_kept *kept;
	unsigned slot;
	for (i = 0; i < 4 * count; i++)
		hash = (hash ^ words[i]) * 0x01000193u + (hash >> 15);
	kept = port_row_kept_find(words, count, hash, &slot);
	if (kept)
	{
		port_row_code_counted[PORT_CODE_FOUND]++;
		port_row_shape = kept->shape;
	}
	else if (!port_row_code_failed)
	{
		kept = port_row_kept_make(words, count, hash, slot);
		if (!kept)
		{
			port_row_code_failed = 1;
			port_row_kept_forget();
		}
	}
	port_row_code = kept ? kept->code : NULL;
	return port_row_code != NULL;
}
#else
int port_row_code_find(void)
{
	return 0;
}
#endif

/* ---- a block ---- */

/* takes the processor's flag for an operation with no answer off, and returns whether it was on */
static int port_invalid_flag_take(void)
{
#ifdef PORT_ROW_CODE_ARM64
	/* (bit 0 of FPSR alone, without the control word's translation) */
	unsigned long long flags;
	__asm__ __volatile__("mrs %0, fpsr" : "=r"(flags));
	if (flags & 1u)
		__asm__ __volatile__("msr fpsr, %0" : : "r"(flags & ~1ull));
	return (int)(flags & 1u);
#else
	unsigned const flags = _mm_getcsr();
	if (flags & _MM_EXCEPT_INVALID)
		_mm_setcsr(flags & ~(unsigned)_MM_EXCEPT_INVALID);
	return (flags & _MM_EXCEPT_INVALID) != 0;
#endif
}

/* The code multiplies with the host's plain instruction, whose product of 0 and an infinity or a NaN is a NaN where
   port_row_mul's is 0. Giving every product port_row_mul's look would cost the code more than the products themselves, for
   something a few vertices in ten million come to, so the processor's own flag is asked once a block instead: it is set by
   a product of 0 and an infinity, and by a compare, a minimum, a maximum or a conversion that takes a NaN in, and it stays
   set. A NaN that should have been 0 either sets it where it is made; or came in from an input or a constant, and then goes
   from operation to operation as a NaN until one of those takes it (the lane-by-lane operations say so themselves,
   port_row_code_scalar), or it reaches a result, which the code looks at at its end; or nothing reads it. The flag set for
   another reason costs the block a second run and nothing else */
int port_row_code_run(port_row rows[PORT_ROWS], int groups)
{
	port_row_code_counted[PORT_CODE_RUN]++;
	port_invalid_flag_take();
	port_row_code(&rows[0][0], groups);
	if (!port_invalid_flag_take())
		return 1;
	port_row_code_again++;
	return 0;
}
