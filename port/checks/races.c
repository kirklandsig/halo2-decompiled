/* port/checks/races.c: finds memory that two threads use in no order (run.py --threads).

   The console had one processor. A thread ran until it waited or was put aside, so two threads that shared a value without
   a lock were seldom in each other's way. A PC runs both at the same moment, and an ARM processor may show one thread's
   writes to another in another order than they were made in.

   The compiler has a checker for this, but its library is for 64-bit programs and the game is a 32-bit one. What the
   compiler puts into the code is the same for both: a call before each read and write of memory (__tsan_read4 and the like).
   This file has those calls. Begin with races_look, which looks at one access, and with races_take and races_give, by which
   threads meet.

   How it finds a race. Each thread counts its own steps: a new one begins each time that it gives others what it knows
   (races_give, races_give_start). It also knows of every other thread how far that one had come when the
   two last met: the row of these numbers is its clock. Two threads meet where one gives a mutex back and the other takes it,
   where one starts another or waits for its end, and at a value that both reach with an atomic call or as volatile. For each
   four bytes of memory the file keeps who wrote them last and who read them last, and at which step. An access by a thread
   whose clock has not come to that step yet is a race, whether or not anything went wrong this time.

   What it does not see: an access in assembly or in a library of the host's (but for the reads of files below); a race with
   any but the last thread that read the same bytes; the drawing (races_left_out.txt); a plain access that the compiler
   itself moved to the other side of a volatile one, which C++ lets it do.

   A report is one line (race_reports.py reads it), and each pair of places has one. A line that begins with "race: " and has
   no address says that the file had no room for something, and what the reports are worth from there on.

   What differs between the systems (memory, the log, a value for each thread, and the calls where threads meet) is in
   races_linux.h and races_windows.h. */

#if defined(__has_feature)
/* PORT_CHECKS_RACES_GIVEN leaves this file empty: run.py --command makes its object once and brings it to each link
   of the
   command, those of the whole game too. */
#if __has_feature(thread_sanitizer) && !defined(PORT_CHECKS_RACES_GIVEN)

#ifdef _WIN32
#include <stddef.h>
#include <stdint.h>
void *__cdecl memcpy(void *to, const void *from, size_t size);
void *__cdecl memmove(void *to, const void *from, size_t size);
void *__cdecl memset(void *to, int value, size_t size);
#else
#define _GNU_SOURCE
#undef _TIME_BITS
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#endif

/* Nothing here is looked at itself. Some of the game's assembly blocks count on registers that no block names, and the
   compiler puts a call between two of them: so an entry of this file gives every register back, and none of its code uses
   the vector and floating-point ones. (An entry may not end in a jump to another function: clang gives the registers back
   before such a jump, and that function's arguments are lost.) */
#define RACES_OWN __attribute__((disable_sanitizer_instrumentation, target("general-regs-only")))
#define RACES_ENTRY RACES_OWN __attribute__((no_caller_saved_registers, disable_tail_calls))
#define RACES_INLINE static inline RACES_OWN __attribute__((always_inline))

#ifndef RACES_MEETING_BITS
#define RACES_MEETING_BITS 20	/* the drawing has an atomic value for each piece of work, some hundred thousand in all */
#endif

enum
{
	RACES_THREADS = 32,		/* threads at one time; a number is given again when its thread is over */
	RACES_STEPS = (1 << 30) - 1,	/* the most that a mark has room for; the drawing takes some hundred thousand a second */
	RACES_CALLERS = 512,		/* kept for each thread; deeper ones are counted alone */
	RACES_SAID_CALLERS = 8,
	RACES_FIRST = 3,		/* the functions that a thread began in: the port has two that start another */
	RACES_PAGE_BITS = 15,		/* what is kept for a page is a whole number of the 64 KB pieces that Windows gives */
	RACES_MEETINGS = 1 << RACES_MEETING_BITS,
	RACES_PAIRS = 1 << 12,
	RACES_WRITES = 1, RACES_ATOMIC = 2,	/* what kind of access: a read that is not atomic is neither */
	/* races_access.when: the low bits of the step, and after them the thread's number */
	RACES_THREAD_SHIFT = 27, RACES_LOW_STEP = (1 << RACES_THREAD_SHIFT) - 1,
	/* races_access.where: a bit for each of the four bytes, whether it was atomic, the high bits of the step, and after these
	   the place in the program */
	RACES_BYTES = 15, RACES_WAS_ATOMIC = 16, RACES_HIGH_STEP_SHIFT = 5, RACES_HIGH_STEP = 7 << RACES_HIGH_STEP_SHIFT,
	RACES_PLACE_SHIFT = 8,
	RACES_ELSEWHERE = (1 << (32 - RACES_PLACE_SHIFT)) - 1	/* a place in a library, which is too far away for its number */
};

/* with the alignment that the processor's own instruction for eight bytes is used at; the platform's is four */
typedef uint64_t races_eight __attribute__((aligned(8), may_alias));

/* The mark that an access to four bytes leaves: which thread did it, at which of its steps and in which place. A word
   has three
   marks for its four bytes: the last write's, the last read's, and in written_before that of an earlier write. The
   earlier one
   is kept when it reached a byte that the next write did not, since flags of one byte lie side by side. */
struct races_access { uint32_t when, where; };
struct races_word { struct races_access written, written_before, read; };

struct races_thread
{
	uint32_t clock[RACES_THREADS];
	uint32_t number;
	uint32_t depth;
	uint32_t callers[RACES_CALLERS];
	uint32_t first[RACES_FIRST];	/* a place in each of the functions that it is in, from the outermost one */
	uint32_t flag_at, flag_size, flag_from;	/* a flag that it is about to read, and the place that does (races_settle) */
	int runs, meets;	/* whether its number is taken; whether it is inside races_take or races_give */
};

/* a mutex, or a value that threads meet at, with what those who gave it away knew */
struct races_meeting { uintptr_t at; uint32_t clock[RACES_THREADS]; };

static struct races_word *races_memory[1 << (32 - RACES_PAGE_BITS)];
static struct races_thread races_threads[RACES_THREADS];
static struct races_meeting races_meetings[RACES_MEETINGS];
static races_eight races_pairs[RACES_PAIRS];	/* two places in the program that were told of */
static volatile int races_locked;

/* ---- what the system's own file has for this one ---- */

/* the calling thread, NULL before its first call here */
RACES_INLINE struct races_thread *races_self(void);
static RACES_OWN void races_set_self(struct races_thread *self);
/* what a thread knows at its first call here, from the one that started it; NULL for nothing */
static RACES_OWN const uint32_t *races_parent(void);
/* new memory, all of it zero, or NULL; and its end */
static RACES_OWN void *races_get_memory(size_t size);
static RACES_OWN void races_free_memory(void *memory, size_t size);
/* lets another thread run */
static RACES_OWN void races_yield(void);
/* puts the lowest address of the calling thread's stack into *low and returns its size, 0 where the system does not say */
static RACES_OWN size_t races_stack(uintptr_t *low);
/* opens the log that RACES_LOG names, with the number of the process after the name (unset: the standard error), and writes
   the program's path */
static RACES_OWN void races_open_log(void);
static RACES_OWN void races_write(const char *line, size_t size);
/* before the first report: what keeps the program's names for the reader */
static RACES_OWN void races_keep_program(void);
static RACES_OWN __attribute__((noreturn)) void races_end_program(void);
/* the program's first byte in memory */
#ifdef _WIN32
extern char races_first_byte[] __asm__("___ImageBase");
#else
extern char races_first_byte[] __asm__("__executable_start") __attribute__((weak));	/* (a library does not ask for it) */
#endif

/* ---- its own lock and memory ---- */

RACES_INLINE void races_lock(void)
{
	int tries = 0;
	while (__atomic_exchange_n(&races_locked, 1, __ATOMIC_ACQUIRE))
		if (++tries % 64 == 0)
			races_yield();
}

RACES_INLINE void races_unlock(void)
{
	__atomic_store_n(&races_locked, 0, __ATOMIC_RELEASE);
}

/* the words kept for a page of memory; a page that nobody has used yet gets them */
static RACES_OWN __attribute__((noinline)) struct races_word *races_new_page(uintptr_t page)
{
	const size_t size = (sizeof(struct races_word) / 4) << RACES_PAGE_BITS;
	struct races_word *words = races_get_memory(size), *there = NULL;
	if (!words)
		return NULL;
	if (__atomic_compare_exchange_n(&races_memory[page], &there, words, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return words;
	races_free_memory(words, size);
	return there;
}

/* Clears the marks on a piece of memory that has a new owner: an access from before is no race with one of the new
   owner's. */
static RACES_OWN void races_forget(uintptr_t at, size_t size)
{
	uintptr_t end = (at + size + 3) & ~(uintptr_t)3;
	at &= ~(uintptr_t)3;
	while (at < end)
	{
		uintptr_t next = (at | ((1u << RACES_PAGE_BITS) - 1)) + 1;
		struct races_word *words = races_memory[at >> RACES_PAGE_BITS];
		uintptr_t stop = next && next < end ? next : end;
		if (words)
		{
			void *first = &words[(at & ((1u << RACES_PAGE_BITS) - 1)) / 4];
			size_t count = (stop - at) / 4 * (sizeof(struct races_word) / 4);
			__asm__ __volatile__("rep stosl" : "+D"(first), "+c"(count) : "a"(0) : "memory");
		}
		at = stop;
	}
}

/* Writes a line to the log on what this file had no room for, only the first time that the program comes to this
   place. */
#define RACES_SAY_FULL(text) \
	{ \
		static int said; \
		if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED)) \
			races_write(text "\n", sizeof(text)); \
	}

/* ---- the threads ---- */

/* the thread that asks, which takes a number at the first of its calls here */
static RACES_OWN __attribute__((noinline)) struct races_thread *races_new_thread(void)
{
	const uint32_t *parent = races_parent();
	struct races_thread *self = NULL;
	uintptr_t low;
	size_t size;
	int i;
	races_lock();
	for (i = 0; i < RACES_THREADS && !self; i++)
		if (!races_threads[i].runs)
			self = &races_threads[i];
	if (!self)
	{
		RACES_SAY_FULL("race: more threads at once than races.c has numbers for: the program ends here");
		races_end_program();
	}
	self->runs = 1;
	self->number = self - races_threads;
	self->depth = self->flag_at = 0;
	for (i = 0; i < RACES_FIRST; i++)
		self->first[i] = 0;
	for (i = 0; i < RACES_THREADS; i++)
		if ((uint32_t)i != self->number)
			self->clock[i] = parent ? parent[i] : 0;
	self->clock[self->number]++;
	races_unlock();
	races_set_self(self);
	/* (its stack lies where another thread's may have been) */
	if (self->number && (size = races_stack(&low)))
		races_forget(low, size);
	return self;
}

/* the calling thread is over: its number is free again */
static RACES_OWN void races_leave(void)
{
	races_lock();
	races_self()->runs = 0;
	races_unlock();
}

/* Puts into clock what a thread that is about to start knows: all that self, which starts it, did before. Then the next
   step of self begins. */
static RACES_OWN void races_give_start(struct races_thread *self, uint32_t *clock)
{
	int i;
	for (i = 0; i < RACES_THREADS; i++)
		clock[i] = self->clock[i];
	self->clock[self->number]++;
}

RACES_INLINE void races_settle(struct races_thread *self);

/* The calling thread, which gets a number if it has none. A flag that it was about to read at its last call is looked at
   first (races_settle). */
RACES_INLINE struct races_thread *races_me(void)
{
	struct races_thread *self = races_self();
	if (!self)
		return races_new_thread();
	if (self->flag_at)
		races_settle(self);
	return self;
}

/* ---- where threads meet ---- */

/* The meeting at an address. The caller holds the lock. make: a new one is made where there is none. NULL when there
   is none,
   or no room for a new one: the search ends after 64 places. The factor spreads the addresses over the table. */
RACES_INLINE struct races_meeting *races_meeting_at(uintptr_t at, int make)
{
	uint32_t i = (uint32_t)(at >> 2) * 2654435761u >> (32 - RACES_MEETING_BITS), tries;
	for (tries = 0; tries < 64; tries++, i = (i + 1) % RACES_MEETINGS)
	{
		if (races_meetings[i].at == at)
			return &races_meetings[i];
		if (!races_meetings[i].at)
		{
			if (make)
				races_meetings[i].at = at;
			return make ? &races_meetings[i] : NULL;
		}
	}
	if (make)
		RACES_SAY_FULL("race: more places where threads meet than races.c has room for: some reports may be of values that are "
			"in order");
	return NULL;
}

/* races_take: the thread learns what those who gave this away knew. races_give: it adds what it knows to the meeting
   at this
   address, and its next step begins. Both do nothing while the thread is inside one of them already: a signal can
   stop it
   there, and what the runtime then does would wait for a lock that its own thread holds. */
static RACES_OWN void races_take(struct races_thread *self, uintptr_t at)
{
	struct races_meeting *meeting;
	int i;
	if (self->meets)
		return;
	self->meets = 1;
	races_lock();
	meeting = races_meeting_at(at, 0);
	for (i = 0; meeting && i < RACES_THREADS; i++)
		if (meeting->clock[i] > self->clock[i])
			self->clock[i] = meeting->clock[i];
	races_unlock();
	self->meets = 0;
}

static RACES_OWN void races_give(struct races_thread *self, uintptr_t at)
{
	struct races_meeting *meeting;
	int i;
	if (self->meets)
		return;
	self->meets = 1;
	races_lock();
	meeting = races_meeting_at(at, 1);
	for (i = 0; meeting && i < RACES_THREADS; i++)
		if (self->clock[i] > meeting->clock[i])
			meeting->clock[i] = self->clock[i];
	if (self->clock[self->number]++ == RACES_STEPS)
		RACES_SAY_FULL("race: a thread has met others more often than races.c can count: nothing that it does from here on is in "
			"a report");
	races_unlock();
	self->meets = 0;
}

/* ---- the reports ---- */

static RACES_OWN char *races_put(char *out, const char *text)
{
	while (*text)
		*out++ = *text++;
	return out;
}

static RACES_OWN char *races_put_hex(char *out, uint32_t value)
{
	int shift = 28;
	out = races_put(out, " 0x");
	for (; shift >= 0; shift -= 4)
		*out++ = "0123456789abcdef"[value >> shift & 15];
	return out;
}

RACES_INLINE uint32_t races_thread_of(struct races_access access)
{
	return access.when >> RACES_THREAD_SHIFT;
}

RACES_INLINE uint32_t races_step_of(struct races_access access)
{
	return (access.where & RACES_HIGH_STEP) << (RACES_THREAD_SHIFT - RACES_HIGH_STEP_SHIFT) | (access.when & RACES_LOW_STEP);
}

/* the address of the place in the program that an access came from, 0 for one in a library */
RACES_INLINE uint32_t races_place_of(struct races_access access)
{
	const uint32_t place = access.where >> RACES_PLACE_SHIFT;
	return place == RACES_ELSEWHERE ? 0 : place + (uint32_t)races_first_byte;
}

/* Writes one access into a report's line and gives the line's new end: "KIND HOW thread NUMBER FIRST FIRST FIRST". KIND is
   read or write, HOW is plain or atomic, and each FIRST is a place in a function that the thread began in, 0 for none. The
   main thread has number 0. */
static RACES_OWN char *races_put_access(char *out, int kind, uint32_t thread)
{
	int i;
	out = races_put(out, kind & RACES_WRITES ? "write" : "read");
	out = races_put(out, kind & RACES_ATOMIC ? " atomic thread" : " plain thread");
	out = races_put_hex(out, thread);
	for (i = 0; i < RACES_FIRST; i++)
		out = races_put_hex(out, races_threads[thread].first[i]);
	return out;
}

/* Whether a pair of places is to be reported now. The call keeps the pair, so the answer is 1 only once for each. It
   is 0 as
   well when there is no room to keep it. */
static RACES_OWN int races_new_pair(uint32_t pc, uint32_t place)
{
	const uint64_t pair = (uint64_t)pc << 32 | place;
	uint32_t i = (pc * 31 ^ place) * 2654435761u % RACES_PAIRS, tries;
	for (tries = 0; tries < RACES_PAIRS; tries++, i = (i + 1) % RACES_PAIRS)
	{
		uint64_t there = 0;
		if (__atomic_compare_exchange_n(&races_pairs[i], &there, pair, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			return 1;
		if (there == pair)
			return 0;
	}
	RACES_SAY_FULL("race: more pairs of places than races.c has room for: some are in no report");
	return 0;
}

/* Reports a race between the access that is looked at now and an earlier one, whose mark is before. Each pair of places gets
   one line (races_new_pair):
   "race: ADDRESS KIND HOW thread NUMBER FIRST... at PLACE CALLER... after KIND HOW thread NUMBER FIRST... at PLACE".
   ADDRESS is the first byte of the access in the four that were looked at. The part before "after" is the access now. It
   has up to RACES_SAID_CALLERS callers, and none when the thread is deeper than RACES_CALLERS. */
static RACES_ENTRY __attribute__((noinline)) void races_report(uintptr_t at, struct races_thread *self, uint32_t pc, int kind,
	struct races_access before, int before_kind)
{
	char line[512], *out = line;
	uint32_t place = races_place_of(before), i;
	if (!races_new_pair(pc, place))
		return;
	races_keep_program();
	out = races_put(out, "race:");
	out = races_put_hex(out, at);
	*out++ = ' ';
	out = races_put_access(out, kind, self->number);
	out = races_put(out, " at");
	out = races_put_hex(out, pc);
	for (i = 0; i < RACES_SAID_CALLERS && i < self->depth && self->depth <= RACES_CALLERS; i++)
		out = races_put_hex(out, self->callers[self->depth - 1 - i]);
	out = races_put(out, " after ");
	out = races_put_access(out, before_kind | (before.where & RACES_WAS_ATOMIC ? RACES_ATOMIC : 0), races_thread_of(before));
	out = races_put(out, " at");
	out = races_put_hex(out, place);
	*out++ = '\n';
	races_write(line, out - line);
}

/* ---- the accesses ---- */

/* whether an earlier access is one that this thread has not heard of; two atomic ones are never a race */
RACES_INLINE int races_unheard(const struct races_thread *self, struct races_access before, uint32_t bytes, int kind)
{
	uint32_t thread = races_thread_of(before);
	return races_step_of(before) > self->clock[thread] && thread != self->number && before.where & bytes &&
		!(kind & RACES_ATOMIC && before.where & RACES_WAS_ATOMIC);
}

/* Puts a mark in the place of another and gives that one back, in one step. Two threads may come to a value at the same
   moment, and each would look before the other has left its mark. So one that is new to the value leaves its own first and then
   looks once more (races_look_again). A write gets the last write's mark back in the same step. A read's mark lies beside the
   write's: there the strict order of the exchange keeps the two steps in their order. */
RACES_INLINE struct races_access races_swap(struct races_access *place, struct races_access now)
{
	const uint64_t before = __atomic_exchange_n((races_eight *)place, (uint64_t)now.where << 32 | now.when, __ATOMIC_SEQ_CST);
	return (struct races_access){(uint32_t)before, (uint32_t)(before >> 32)};
}

/* The second look: reports a race with the mark that is there now, if it is another than the one seen at first and the thread
   has not heard of it. The answer is the mark that is there now. */
RACES_INLINE struct races_access races_look_again(struct races_thread *self, uintptr_t at, uint32_t pc, int kind,
	struct races_access seen, struct races_access there, uint32_t bytes, int there_kind)
{
	if (there.when != seen.when && races_unheard(self, there, bytes, kind))
		races_report(at, self, pc, kind, there, there_kind);
	return there;
}

/* What a flag tells by itself to the thread that reads it: how far the one that wrote it had come. A meeting tells what that
   one knew of the others as well, where there was room for it. */
RACES_INLINE void races_hear(struct races_thread *self, struct races_access written)
{
	const uint32_t thread = races_thread_of(written), step = races_step_of(written);
	if (thread != self->number && step > self->clock[thread])
		self->clock[thread] = step;
}

/* Puts off the look at a flag that the thread is about to read until its next call here (races_settle). The compiler's call
   for a read comes before the read. A flag that the thread then finds set may have been set in between, so it is taken as read
   at the next call: by then the thread has met with whoever set it. */
RACES_INLINE void races_expect(struct races_thread *self, uintptr_t at, uint32_t size, uintptr_t pc)
{
	self->flag_at = at;
	self->flag_size = size;
	self->flag_from = pc;
}

/* Looks at one access of a thread. For each four bytes, a word, it reports a race with a mark that the thread has not heard
   of, and leaves the access's own mark. kind: RACES_WRITES, RACES_ATOMIC, both, or 0 for a plain read. pc: the access's place in the
   program. A plain read of what another wrote as a flag, volatile or atomic, is told of and is a meeting all the
   same, since the processor keeps the order of the reads: else all that the flag announces would be told of too. */
RACES_INLINE void races_look(struct races_thread *self, uintptr_t at, uint32_t size, int kind, uintptr_t pc)
{
	const uint32_t step = self->clock[self->number];
	const uint32_t when = self->number << RACES_THREAD_SHIFT | (step & RACES_LOW_STEP);
	const uint32_t place = pc - (uintptr_t)races_first_byte;
	const uint32_t where = (place < RACES_ELSEWHERE ? place : RACES_ELSEWHERE) << RACES_PLACE_SHIFT |
		(step >> (RACES_THREAD_SHIFT - RACES_HIGH_STEP_SHIFT) & RACES_HIGH_STEP) |
		(kind & RACES_ATOMIC ? RACES_WAS_ATOMIC : 0);
	const uintptr_t end = at + size;
	uintptr_t word = at & ~(uintptr_t)3;
	for (; word < end; word += 4)
	{
		const uintptr_t first = word < at ? at : word;	/* the first byte of this word that the access reaches */
		uint32_t bytes = RACES_BYTES;	/* and all that it reaches, a bit for each */
		struct races_word *words = races_memory[word >> RACES_PAGE_BITS], *it;
		struct races_access now = {when, where}, written, written_before, read;
		if (word < at)
			bytes &= RACES_BYTES << (at - word);
		if (end - word < 4)
			bytes &= RACES_BYTES >> (4 - (end - word));
		if (!words && !(words = races_new_page(word >> RACES_PAGE_BITS)))
			return;
		it = &words[(word & ((1u << RACES_PAGE_BITS) - 1)) / 4];
		written = it->written;
		written_before = it->written_before;
		read = it->read;
		now.where |= bytes;
		if (races_unheard(self, written, bytes, kind))
			races_report(first, self, pc, kind, written, RACES_WRITES);
		if (races_unheard(self, written_before, bytes, kind))
			races_report(first, self, pc, kind, written_before, RACES_WRITES);
		/* A read: it leaves its mark, looks at the last write once more, and then sees whether what it read is a flag. */
		if (!(kind & RACES_WRITES))
		{
			struct races_access flag;
			/* (the thread has read here in this same step: it is not new to the value and needs no second look) */
			if (read.when == when)
				it->read = now;
			else
			{
				races_swap(&it->read, now);
				written = races_look_again(self, first, pc, kind, written, it->written, bytes, RACES_WRITES);
			}
			flag = written.where & bytes ? written : written_before;
			if (flag.where & RACES_WAS_ATOMIC && flag.where & bytes)
			{
				if (kind & RACES_ATOMIC)
					races_hear(self, flag);
				else
					races_expect(self, at, size, pc);
			}
			continue;
		}
		/* A write: it is held against the last read too, and its mark takes the place of the last write's. */
		if (races_unheard(self, read, bytes, kind))
			races_report(first, self, pc, kind, read, 0);
		if (written.where & RACES_BYTES & ~bytes)
			it->written_before = written;
		/* (as with a read: the thread wrote here in this same step, so its earlier look holds) */
		if (written.when == when)
		{
			it->written = now;
			continue;
		}
		races_look_again(self, first, pc, kind, written, races_swap(&it->written, now), bytes, RACES_WRITES);
		races_look_again(self, first, pc, kind, read, it->read, bytes, 0);
	}
}

RACES_INLINE void races_settle(struct races_thread *self)
{
	uint32_t at = self->flag_at;
	self->flag_at = 0;
	races_take(self, at);
	races_look(self, at, self->flag_size, RACES_ATOMIC, self->flag_from);
}

#define RACES_PC ((uintptr_t)__builtin_return_address(0))
#define RACES_LOOK(at, size, kind) races_look(races_me(), (uintptr_t)(at), size, kind, RACES_PC)
#define RACES_TAKE(at) races_take(races_me(), (uintptr_t)(at))
#define RACES_GIVE(at) races_give(races_me(), (uintptr_t)(at))

/* The compiler has each file of the program call this before its first function. (A Windows program's own start comes earlier
   still, so the main thread may be known by then.) */
RACES_ENTRY void __tsan_init(void)
{
	static int opened;
	if (opened++)
		return;
	races_me();
	races_open_log();
}
RACES_ENTRY void __tsan_func_entry(void *caller)
{
	struct races_thread *self = races_me();
	if (self->depth < RACES_CALLERS)
		self->callers[self->depth] = (uint32_t)caller;
	if (self->depth < RACES_FIRST)
		self->first[self->depth] = RACES_PC;
	self->depth++;
}
RACES_ENTRY void __tsan_func_exit(void)
{
	struct races_thread *self = races_me();
	if (self->depth)
		self->depth--;
}

/* Looks at an access to a volatile value that the compiler did not make an atomic one. It counts as atomic and is a
   meeting:
   a write at once, a read at the thread's next call here (races_expect). */
RACES_INLINE void races_look_volatile(uintptr_t at, uint32_t size, int kind, uintptr_t pc)
{
	struct races_thread *self = races_me();
	if (kind & RACES_WRITES)
	{
		races_look(self, at, size, RACES_WRITES | RACES_ATOMIC, pc);
		races_give(self, at);
		return;
	}
	races_expect(self, at, size, pc);
}

#define RACES_CALL(name, looks) RACES_ENTRY void __tsan_##name(void *at) { looks; }
#define RACES_CALLS(size) \
	RACES_CALL(read##size, RACES_LOOK(at, size, 0)) \
	RACES_CALL(write##size, RACES_LOOK(at, size, RACES_WRITES)) \
	RACES_CALL(unaligned_read##size, RACES_LOOK(at, size, 0)) \
	RACES_CALL(unaligned_write##size, RACES_LOOK(at, size, RACES_WRITES)) \
	RACES_CALL(volatile_read##size, races_look_volatile((uintptr_t)at, size, 0, RACES_PC)) \
	RACES_CALL(volatile_write##size, races_look_volatile((uintptr_t)at, size, RACES_WRITES, RACES_PC)) \
	RACES_CALL(unaligned_volatile_read##size, races_look_volatile((uintptr_t)at, size, 0, RACES_PC)) \
	RACES_CALL(unaligned_volatile_write##size, races_look_volatile((uintptr_t)at, size, RACES_WRITES, RACES_PC))
RACES_CALLS(1)
RACES_CALLS(2)
RACES_CALLS(4)
RACES_CALLS(8)
RACES_CALLS(16)

RACES_ENTRY void __tsan_vptr_read(void **at) { RACES_LOOK(at, sizeof(*at), 0); }
RACES_ENTRY void __tsan_vptr_update(void **at, void *value)
{
	/* (each constructor of a class writes the table's address, the same one over again as a rule) */
	if (*at != value)
		RACES_LOOK(at, sizeof(*at), RACES_WRITES);
}

/* the compiler's calls for whole blocks: the C library does them, and may use every register */
RACES_OWN void *__tsan_memcpy(void *to, const void *from, size_t size)
{
	RACES_LOOK(from, size, 0);
	RACES_LOOK(to, size, RACES_WRITES);
	return memcpy(to, from, size);
}
RACES_OWN void *__tsan_memmove(void *to, const void *from, size_t size)
{
	RACES_LOOK(from, size, 0);
	RACES_LOOK(to, size, RACES_WRITES);
	return memmove(to, from, size);
}
RACES_OWN void *__tsan_memset(void *to, int value, size_t size)
{
	RACES_LOOK(to, size, RACES_WRITES);
	return memset(to, value, size);
}

/* ---- the atomic calls: done in the strictest order, and each but the two fences is a meeting ---- */

#define RACES_CHANGE(bits, type, name, expression) \
	RACES_ENTRY type __tsan_atomic##bits##_##name(volatile type *at, type value, int order) \
	{ \
		RACES_TAKE(at); \
		RACES_LOOK(at, sizeof(type), RACES_WRITES | RACES_ATOMIC); \
		RACES_GIVE(at); \
		return expression; \
	}
#define RACES_COMPARE_EXCHANGE(bits, type, name) \
	RACES_ENTRY int __tsan_atomic##bits##_##name(volatile type *at, type *wanted, type value, int order, int otherwise) \
	{ \
		RACES_TAKE(at); \
		RACES_LOOK(at, sizeof(type), RACES_WRITES | RACES_ATOMIC); \
		RACES_GIVE(at); \
		return __atomic_compare_exchange_n(at, wanted, value, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
	}
/* (what a load finds was given before it was stored, so a load looks for it afterwards) */
#define RACES_ATOMICS(bits, type) \
	RACES_ENTRY type __tsan_atomic##bits##_load(const volatile type *at, int order) \
	{ \
		type value = __atomic_load_n(at, __ATOMIC_SEQ_CST); \
		RACES_TAKE(at); \
		RACES_LOOK(at, sizeof(type), RACES_ATOMIC); \
		return value; \
	} \
	RACES_ENTRY void __tsan_atomic##bits##_store(volatile type *at, type value, int order) \
	{ \
		RACES_LOOK(at, sizeof(type), RACES_WRITES | RACES_ATOMIC); \
		RACES_GIVE(at); \
		__atomic_store_n(at, value, __ATOMIC_SEQ_CST); \
	} \
	RACES_CHANGE(bits, type, exchange, __atomic_exchange_n(at, value, __ATOMIC_SEQ_CST)) \
	RACES_CHANGE(bits, type, fetch_add, __atomic_fetch_add(at, value, __ATOMIC_SEQ_CST)) \
	RACES_CHANGE(bits, type, fetch_sub, __atomic_fetch_sub(at, value, __ATOMIC_SEQ_CST)) \
	RACES_CHANGE(bits, type, fetch_and, __atomic_fetch_and(at, value, __ATOMIC_SEQ_CST)) \
	RACES_CHANGE(bits, type, fetch_or, __atomic_fetch_or(at, value, __ATOMIC_SEQ_CST)) \
	RACES_CHANGE(bits, type, fetch_xor, __atomic_fetch_xor(at, value, __ATOMIC_SEQ_CST)) \
	RACES_COMPARE_EXCHANGE(bits, type, compare_exchange_strong) \
	RACES_COMPARE_EXCHANGE(bits, type, compare_exchange_weak) \
	RACES_ENTRY type __tsan_atomic##bits##_compare_exchange_val(volatile type *at, type wanted, type value, int order, \
		int otherwise) \
	{ \
		__tsan_atomic##bits##_compare_exchange_strong(at, &wanted, value, order, otherwise); \
		return wanted; \
	}
RACES_ATOMICS(8, uint8_t)
RACES_ATOMICS(16, uint16_t)
RACES_ATOMICS(32, uint32_t)
RACES_ATOMICS(64, races_eight)
RACES_ENTRY void __tsan_atomic_thread_fence(int order) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
RACES_ENTRY void __tsan_atomic_signal_fence(int order) { __atomic_signal_fence(__ATOMIC_SEQ_CST); }

/* ---- the system's calls where threads meet, and its memory ---- */

#ifdef _WIN32
#include "races_windows.h"
#else
#include "races_linux.h"
#endif

#endif
#endif
