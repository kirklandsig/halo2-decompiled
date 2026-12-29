/* port/graphics/graphics_program_code.c: compiles vertex programs to machine code
   for the blocks of vertices in graphics_program_rows.c and caches the code for reuse.
   Start at port_row_code_find to see how a program gets its code.
   Start at port_row_code_run to see how a block runs and when it needs the loops.

   The plan lists a program's steps and the rows each step reads and writes
   (port_row_step and port_row_shape in graphics_program_internal.h). A row
   is one part of one register for every vertex of a block. The loops in
   graphics_program_rows.c interpret the plan for every block of vertices.
   The writers in vertex_code_x86.h and vertex_code_arm64.h
   decide the operations, masks, operand locations and signs once per program.
   The values of constants can still change between draws.

   A program is compiled whole or in two parts (enum port_program_part).
   The first finds where a vertex lies. The second computes all its other results.
   port_row_code_parts_pay estimates whether running the two parts saves work.
   It assumes that two in five vertices need the second part.

   The cache's key is the program's instruction words and the part of the
   program that the code works out. The cache keeps the
   code and the row layout until the table or code memory fills, then clears
   both. The loops run on other processors, when executable memory is
   unavailable or when the writer declines a program.

   HALO2_PORT_VERTEX_CODE selects machine code by default or with 1.
   Set it to 0 for the loops. With check, run both from the same input rows
   and compare the vertex outputs bit for bit, using the loops' results where the code raises the invalid flag. */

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
		if (asked && !strcmp(asked, "check"))
			port_row_code_asked = 2;
		else if (asked && !strcmp(asked, "0"))
			port_row_code_asked = 0;
		else
			port_row_code_asked = 1;
	}
	return port_row_code_asked;
}

/* Selects the mode for subsequent blocks and returns the previous mode.
   Mode 0 runs the loops, 1 runs the code, 2 runs both and compares them.
   After -1 the next port_row_code_mode reads HALO2_PORT_VERTEX_CODE again.
   The next block looks up the selected program again. */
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

#define PORT_ROW_CODE_BYTES (4u << 20)      /* the mapping: each program's words and code in turn */
#define PORT_ROW_CODE_ALIGNMENT 64u         /* byte alignment of the next entry after generated code */
#define PORT_ROW_CODE_MOST 1024u            /* programs kept, each part of one counted by itself */
#define PORT_ROW_CODE_SLOTS 2048u           /* the table's places, a power of two above it */
/* Reserve this many bytes per step and one extra share for the entry
   and exit code together. The x86 writer omits bounds checks. It uses
   fewer than 650 bytes per step and fewer than 300 for entry and exit. */
#ifdef PORT_ROW_CODE_ARM64
#define PORT_ROW_CODE_STEP 4096u
#else
#define PORT_ROW_CODE_STEP 1024u
#endif

struct port_row_kept
{
	DWORD hash, count;                      /* the words' hash and the part; the program's steps */
	DWORD const *words;                     /* the program's words, in the mapping */
	port_row_code_entry *code;              /* NULL: refused */
	unsigned work;                          /* what four vertices take, in instructions (port_row_kept_work) */
	struct port_row_shape shape;
};
static struct port_row_kept port_row_kept[PORT_ROW_CODE_MOST];
static unsigned short port_row_kept_at[PORT_ROW_CODE_SLOTS];   /* one more than the program's number; 0 none */
static unsigned port_row_kept_count;
/* the selected program's, a part each; NULL: not looked up yet, or no code can be kept */
static struct port_row_kept *port_row_selected[PORT_PROGRAM_PARTS];
static DWORD port_row_selected_hash;        /* its words' hash; 0: not worked out yet */
static unsigned char *port_row_code_memory, *port_row_code_next;
static int port_row_code_failed;            /* A page allocation or permission change failed. Use the loops thereafter. */

#ifdef PORT_ROW_CODE_ARM64
#include "vertex_code_arm64.h"
#else
#include "vertex_code_x86.h"
#endif

static void port_row_kept_forget(void)
{
	memset(port_row_kept_at, 0, sizeof(port_row_kept_at));
	memset(port_row_selected, 0, sizeof(port_row_selected));
	port_row_kept_count = 0;
	port_row_code_next = port_row_code_memory;
}

/* Returns the cached entry for this part of the program if the instruction words match. On a miss,
   sets *slot to the empty table entry and returns NULL. */
static struct port_row_kept *port_row_kept_find(DWORD const *words, DWORD count, DWORD hash, enum port_program_part part,
	unsigned *slot)
{
	unsigned at;
	for (at = hash & (PORT_ROW_CODE_SLOTS - 1); port_row_kept_at[at]; at = (at + 1) & (PORT_ROW_CODE_SLOTS - 1))
	{
		struct port_row_kept *kept = &port_row_kept[port_row_kept_at[at] - 1];
		if (kept->hash == hash && kept->count == count && kept->shape.part == part &&
			!memcmp(kept->words, words, sizeof(port_program_memory[0]) * count))
			return kept;
	}
	*slot = at;
	return NULL;
}

/* Returns about how many instructions four vertices take by the plan, for port_row_code_parts_pay to compare. It adds up
   the plan's code (CODE bytes, four an instruction), 32 for reading each input register, and the results' way to the
   vertices: 90 for the whole program, 20 for where a vertex lies, 130 for the rest, whose vertices are also looked up.
   Measured on 64-bit ARM */
static unsigned port_row_kept_work(size_t code)
{
	static unsigned const results[PORT_PROGRAM_PARTS] = { 90, 20, 130 };
	return (unsigned)(code / 4) + 32 * (unsigned)__builtin_popcount(port_row_shape.inputs) + results[port_row_shape.part];
}

/* Copies the program's words to port_row_code_next, writes the plan's code after them and moves port_row_code_next past both.
   If the writer refuses the program, kept->code is NULL and only the words stay.
   The caller makes the pages writable first. end is the end of the room it has reserved. */
static void port_row_kept_write(struct port_row_kept *kept, DWORD const *words, unsigned char const *end)
{
	size_t const bytes = sizeof(port_program_memory[0]) * kept->count;
	uintptr_t const mask = PORT_ROW_CODE_ALIGNMENT - 1;
	unsigned char *code_end;
	kept->words = (DWORD const *)(void const *)port_row_code_next;
	memcpy(port_row_code_next, words, bytes);
	port_row_code_next += bytes;
	if (port_row_code_write(port_row_code_next, (size_t)(end - port_row_code_next), (int)kept->shape.steps, &code_end))
	{
		kept->code = (port_row_code_entry *)(void *)port_row_code_next;
		kept->work = port_row_kept_work((size_t)(code_end - port_row_code_next));
		port_row_code_next = (unsigned char *)(((uintptr_t)code_end + mask) & ~mask);
		port_row_code_counted[PORT_CODE_WRITTEN]++;
	}
	else
	{
		kept->code = NULL;
		port_row_code_counted[PORT_CODE_REFUSED]++;
	}
}

/* Plans and caches the selected program or a part of it. A writer refusal leaves an entry
   with code == NULL. If page allocation or a permission change fails,
   the function returns NULL for the entry itself. */
static struct port_row_kept *port_row_kept_make(DWORD const *words, DWORD count, DWORD hash, enum port_program_part part,
	unsigned slot)
{
	size_t const room = sizeof(port_program_memory[0]) * count + PORT_ROW_CODE_STEP * ((size_t)count + 1);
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
	port_program_plan_rows(part);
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

/* Looks the selected program or a part of it up by its words, and compiles it where it is not kept.
   Returns NULL where no code can be kept. */
static struct port_row_kept *port_row_kept_of(enum port_program_part part)
{
	DWORD const count = port_program_blocks.steps, *words = port_program_memory[port_program_blocks.start];
	DWORD hash, i;
	struct port_row_kept *kept;
	unsigned slot;
	if (!port_row_selected_hash)
	{
		hash = count * 0x9e3779b1u;
		for (i = 0; i < 4 * count; i++)
			hash = (hash ^ words[i]) * 0x01000193u + (hash >> 15);
		port_row_selected_hash = hash;
	}
	hash = port_row_selected_hash + (DWORD)part;
	kept = port_row_kept_find(words, count, hash, part, &slot);
	if (kept)
	{
		port_row_code_counted[PORT_CODE_FOUND]++;
		return kept;
	}
	if (port_row_code_failed)
		return NULL;
	kept = port_row_kept_make(words, count, hash, part, slot);
	if (!kept)
	{
		port_row_code_failed = 1;
		port_row_kept_forget();
	}
	return kept;
}

/* Find or compile the selected program or a part of it and set port_row_code.
   Return 1 if the code can run, 0 if the caller must use the loops. */
int port_row_code_find(enum port_program_part part)
{
	struct port_row_kept *kept = port_row_selected[part];
	if (!kept)
		kept = port_row_kept_of(part);
	port_row_selected[part] = kept;
	if (kept)
		port_row_shape = kept->shape;
	port_row_code = kept ? kept->code : NULL;
	return port_row_code != NULL;
}

void port_row_code_forget_selected(void)
{
	memset(port_row_selected, 0, sizeof(port_row_selected));
	port_row_selected_hash = 0;
}

int port_row_code_parts_pay(void)
{
	unsigned work[PORT_PROGRAM_PARTS];
	int part;
	for (part = 0; part < PORT_PROGRAM_PARTS; part++)
		if (!port_row_selected[part])
			port_row_selected[part] = port_row_kept_of((enum port_program_part)part);
	for (part = 0; part < PORT_PROGRAM_PARTS; part++)
	{
		/* (NULL also where making a later part found the cache full and emptied it of the earlier ones) */
		if (!port_row_selected[part] || !port_row_selected[part]->code)
			return 0;
		work[part] = port_row_selected[part]->work;
	}
	/* (in a level the triangles left name two in five of a draw's vertices, and only those get the second part) */
	return work[PORT_PROGRAM_PLACE] + work[PORT_PROGRAM_REST] * 2 / 5 < work[PORT_PROGRAM_WHOLE];
}
#else
int port_row_code_find(enum port_program_part part)
{
	(void)part;
	return 0;
}

void port_row_code_forget_selected(void) {}

int port_row_code_parts_pay(void)
{
	return 0;
}
#endif

/* ---- a block ---- */

/* Clears the floating-point invalid-operation flag and returns its previous value. */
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

/* Runs the compiled code for one block. Returns 1 to keep its results or 0 to rerun the block in the loops.

   port_row_mul gives zero when either operand is zero, even if the other is infinite or NaN. A machine
   multiply can give NaN instead. Clearing the invalid-operation flag before the block and testing it
   afterward saves testing every product.

   Zero times infinity sets the flag directly. The generated code checks for NaNs that can affect a result
   using port_rc_look on x86 and the running maxima in vertex_code_arm64.h on ARM64. Any other cause
   of the flag also sends the block back through the loops. */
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
