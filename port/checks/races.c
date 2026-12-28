/* port/checks/races.c: finds memory that two threads use in no order (run.py --threads).

   The console had one processor. A thread ran until it waited or was put aside, so two threads that shared a value without
   a lock were seldom in each other's way. A PC runs both at the same moment, and an ARM processor may show one thread's
   writes to another in another order than they were made in.

   The compiler has a checker for this, but its library is for 64-bit programs and the game is a 32-bit one. What the
   compiler puts into the code is the same for both: a call before each read and write of memory (__tsan_read4 and the like).
   This file has those calls.

   How it finds a race. Each thread counts its own steps, and knows of every other thread how far that one had come when the
   two last met: the row of these numbers is its clock. Two threads meet where one gives a mutex back and the other takes it,
   where one starts another or waits for its end, and at a value that both reach with an atomic call or as volatile. For each
   four bytes of memory the file keeps who wrote them last and who read them last, and at which step. An access by a thread
   whose clock has not come to that step yet is a race, whether or not anything went wrong this time.

   What it does not see: an access in assembly or in a library of the host's (but for the reads of files below); a race with
   any but the last thread that read the same bytes; the drawing (races_left_out.txt); a plain access that the compiler
   itself moved to the other side of a volatile one, which C++ lets it do.

   A report is one line (race_reports.py reads it), and each pair of places has one. A line that begins with "race: " and has
   no address says that the file had no room for something, and what the reports are worth from there on.

   A library that a program loads, such as a test's stand-in for one of the host's, may have this file in it as well. It uses
   the program's: run.py has the linker offer these functions to libraries, and the system takes the first of a name. */

#if defined(__has_feature)
#if __has_feature(thread_sanitizer)

#define _GNU_SOURCE
#undef _TIME_BITS
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

/* Nothing here is looked at itself. Some of the game's assembly blocks count on registers that no block names, and the
   compiler puts a call between two of them: so an entry of this file gives every register back, and none of its code uses
   the vector and floating-point ones. */
#define RACES_OWN __attribute__((disable_sanitizer_instrumentation, target("general-regs-only")))
#define RACES_ENTRY RACES_OWN __attribute__((no_caller_saved_registers))
#define RACES_INLINE static inline RACES_OWN __attribute__((always_inline))

#ifndef RACES_MEETING_BITS
#define RACES_MEETING_BITS 20	/* the drawing has an atomic value for each piece of work, some hundred thousand in all */
#endif

enum
{
	RACES_THREADS = 32,		/* threads at one time; a number is given again when its thread is over */
	RACES_STEPS = (1 << 30) - 1,	/* the drawing takes some hundred thousand a second */
	RACES_CALLERS = 512,		/* kept for each thread; deeper ones are counted alone */
	RACES_SAID_CALLERS = 8,
	RACES_FIRST = 3,		/* the functions that a thread began in: the port has two that start another */
	RACES_PAGE_BITS = 12,
	RACES_MEETINGS = 1 << RACES_MEETING_BITS,
	RACES_PAIRS = 1 << 12,
	RACES_KEPT_AS = 8,		/* the letters of "kept as " */
	RACES_WRITES = 1, RACES_ATOMIC = 2,	/* what kind of access: a read that is not atomic is neither */
	/* races_access.when: the low bits of the step, and behind them the thread's number */
	RACES_THREAD_SHIFT = 27, RACES_LOW_STEP = (1 << RACES_THREAD_SHIFT) - 1,
	/* races_access.where: a bit for each of the four bytes, whether it was atomic, the high bits of the step, and behind these
	   the place in the program */
	RACES_BYTES = 15, RACES_WAS_ATOMIC = 16, RACES_HIGH_STEP_SHIFT = 5, RACES_HIGH_STEP = 7 << RACES_HIGH_STEP_SHIFT,
	RACES_PLACE_SHIFT = 8,
	RACES_ELSEWHERE = (1 << (32 - RACES_PLACE_SHIFT)) - 1	/* a place in a library, which is too far away for its number */
};

/* An access to four bytes: which thread did it, at which of its steps and in which place. Of a word the last two writes are
   kept, since flags of one byte lie side by side, and the last read. */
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
	int runs, meets;
};

/* a mutex, or a value that threads meet at, with what those who gave it away knew */
struct races_meeting { uintptr_t at; uint32_t clock[RACES_THREADS]; };

static struct races_word *races_memory[1 << (32 - RACES_PAGE_BITS)];
static struct races_thread races_threads[RACES_THREADS];
static struct races_meeting races_meetings[RACES_MEETINGS];
static uint32_t races_pairs[RACES_PAIRS];
static volatile int races_locked;
static int races_log = 2;
static char races_kept_line[512] = "kept as ";	/* and behind it the name that the program gets beside its log */
static char *const races_kept = races_kept_line + RACES_KEPT_AS;
static size_t races_kept_size;
static __thread struct races_thread *races_self;
static __thread const uint32_t *races_parent;	/* what the thread knew that started this one: none for the first */
static __thread void (*races_once_function)(void);
static __thread pthread_once_t *races_once_at;

extern char __executable_start[] __attribute__((weak)), etext[] __attribute__((weak));	/* (a library does not ask for them) */

/* ---- its own lock and memory ---- */

RACES_INLINE void races_lock(void)
{
	int tries = 0;
	while (__atomic_exchange_n(&races_locked, 1, __ATOMIC_ACQUIRE))
		if (++tries % 64 == 0)
			sched_yield();
}

RACES_INLINE void races_unlock(void)
{
	__atomic_store_n(&races_locked, 0, __ATOMIC_RELEASE);
}

/* the words kept for a page of memory; a page that nobody has used yet gets them */
static RACES_OWN __attribute__((noinline)) struct races_word *races_new_page(uintptr_t page)
{
	const size_t size = (sizeof(struct races_word) / 4) << RACES_PAGE_BITS;
	struct races_word *words = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	struct races_word *there = NULL;
	if (words == MAP_FAILED)
		return NULL;
	if (__atomic_compare_exchange_n(&races_memory[page], &there, words, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return words;
	munmap(words, size);
	return there;
}

/* memory that has a new owner: what was done to it before is no part of its story */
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

/* What this file had no room for, once. */
#define RACES_SAY_FULL(text) \
	{ \
		static int said; \
		if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED)) \
			write(races_log, text "\n", sizeof(text)); \
	}

/* ---- the threads ---- */

/* the thread that asks, which takes a number at the first of its calls here */
static RACES_OWN __attribute__((noinline)) struct races_thread *races_new_thread(void)
{
	struct races_thread *self = NULL;
	pthread_attr_t attributes;
	int i;
	races_lock();
	for (i = 0; i < RACES_THREADS && !self; i++)
		if (!races_threads[i].runs)
			self = &races_threads[i];
	if (!self)
	{
		RACES_SAY_FULL("race: more threads at once than races.c has numbers for: the program ends here");
		_exit(3);
	}
	self->runs = 1;
	self->number = self - races_threads;
	self->depth = self->flag_at = 0;
	for (i = 0; i < RACES_FIRST; i++)
		self->first[i] = 0;
	for (i = 0; i < RACES_THREADS; i++)
		if ((uint32_t)i != self->number)
			self->clock[i] = races_parent ? races_parent[i] : 0;
	self->clock[self->number]++;
	races_unlock();
	races_self = self;
	/* (its stack lies where another thread's may have been) */
	if (self->number && !pthread_getattr_np(pthread_self(), &attributes))
	{
		void *low;
		size_t size;
		if (!pthread_attr_getstack(&attributes, &low, &size))
			races_forget((uintptr_t)low, size);
		pthread_attr_destroy(&attributes);
	}
	return self;
}

RACES_INLINE void races_settle(struct races_thread *self);

RACES_INLINE struct races_thread *races_me(void)
{
	struct races_thread *self = races_self;
	if (!self)
		return races_new_thread();
	if (self->flag_at)
		races_settle(self);
	return self;
}

RACES_INLINE int races_is_program(uintptr_t place)
{
	return place >= (uintptr_t)__executable_start && place < (uintptr_t)etext;
}

/* ---- where threads meet ---- */

/* the meeting at an address; with the lock held. NULL when there is none, or no room for a new one */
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

/* What the threads that gave this away knew, the one that takes it knows now. (A signal can stop a thread in the middle of
   this, and what the runtime then does goes past: it would wait for a lock that its own thread holds.) */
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

/* (0 for a place in a library) */
RACES_INLINE uint32_t races_place_of(struct races_access access)
{
	const uint32_t place = access.where >> RACES_PLACE_SHIFT;
	return place == RACES_ELSEWHERE ? 0 : place + (uint32_t)__executable_start;
}

/* Gives the program a second name beside its log, for the names of the places: a test may build its next program under the
   first one before anybody reads the reports. */
static RACES_OWN __attribute__((noinline)) void races_keep_program(void)
{
	static int kept;
	if (!races_kept_size || __atomic_exchange_n(&kept, 1, __ATOMIC_RELAXED))
		return;
	unlink(races_kept);
	if (!linkat(AT_FDCWD, "/proc/self/exe", AT_FDCWD, races_kept, AT_SYMLINK_FOLLOW))
	{
		races_kept_line[races_kept_size - 1] = '\n';
		write(races_log, races_kept_line, races_kept_size);
	}
}

/* "KIND HOW thread NUMBER FIRST FIRST FIRST": the main thread has number 0 */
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

/* whether a pair of places has not been told of yet */
RACES_INLINE int races_new_pair(uint32_t pair)
{
	uint32_t i = pair * 2654435761u % RACES_PAIRS, tries;
	for (tries = 0; tries < 256; tries++, i = (i + 1) % RACES_PAIRS)
	{
		uint32_t there = 0;
		if (races_pairs[i] == pair)
			return 0;
		if (!races_pairs[i] && __atomic_compare_exchange_n(&races_pairs[i], &there, pair, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			return 1;
	}
	return 0;
}

static RACES_ENTRY __attribute__((noinline)) void races_report(uintptr_t at, struct races_thread *self, uint32_t pc, int kind,
	struct races_access before, int before_kind)
{
	char line[512], *out = line;
	uint32_t place = races_place_of(before), i;
	if (!races_new_pair((pc * 31 ^ place) | 1))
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
	write(races_log, line, out - line);
}

/* ---- the accesses ---- */

/* whether an earlier access is one that this thread has not heard of; two atomic ones are never a race */
RACES_INLINE int races_unheard(const struct races_thread *self, struct races_access before, uint32_t bytes, int kind)
{
	uint32_t thread = races_thread_of(before);
	return races_step_of(before) > self->clock[thread] && thread != self->number && before.where & bytes &&
		!(kind & RACES_ATOMIC && before.where & RACES_WAS_ATOMIC);
}

/* What a flag tells by itself to the thread that reads it: how far the one that wrote it had come. A meeting tells what that
   one knew of the others as well, where there was room for it. */
RACES_INLINE void races_hear(struct races_thread *self, struct races_access written)
{
	const uint32_t thread = races_thread_of(written), step = races_step_of(written);
	if (thread != self->number && step > self->clock[thread])
		self->clock[thread] = step;
}

/* The compiler's call for a read comes before the read. A flag that the thread then finds set may have been set in between, so
   it is taken as read at the thread's next call: by then the thread has met with whoever set it. */
RACES_INLINE void races_expect(struct races_thread *self, uintptr_t at, uint32_t size, uintptr_t pc)
{
	self->flag_at = at;
	self->flag_size = size;
	self->flag_from = pc;
}

/* One thread's access. A plain read of what another wrote as a flag, volatile or atomic, is told of and is a meeting all the
   same, since the processor keeps the order of the reads: else all that the flag announces would be told of too. */
RACES_INLINE void races_look(struct races_thread *self, uintptr_t at, uint32_t size, int kind, uintptr_t pc)
{
	const uint32_t step = self->clock[self->number];
	const uint32_t when = self->number << RACES_THREAD_SHIFT | (step & RACES_LOW_STEP);
	const uint32_t place = pc - (uintptr_t)__executable_start;
	const uint32_t where = (place < RACES_ELSEWHERE ? place : RACES_ELSEWHERE) << RACES_PLACE_SHIFT |
		(step >> (RACES_THREAD_SHIFT - RACES_HIGH_STEP_SHIFT) & RACES_HIGH_STEP) |
		(kind & RACES_ATOMIC ? RACES_WAS_ATOMIC : 0);
	const uintptr_t end = at + size;
	uintptr_t word = at & ~(uintptr_t)3;
	for (; word < end; word += 4)
	{
		uint32_t bytes = RACES_BYTES;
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
			races_report(word < at ? at : word, self, pc, kind, written, RACES_WRITES);
		if (races_unheard(self, written_before, bytes, kind))
			races_report(word < at ? at : word, self, pc, kind, written_before, RACES_WRITES);
		if (!(kind & RACES_WRITES))
		{
			const struct races_access flag = written.where & bytes ? written : written_before;
			it->read = now;
			if (flag.where & RACES_WAS_ATOMIC && flag.where & bytes)
			{
				if (kind & RACES_ATOMIC)
					races_hear(self, flag);
				else
					races_expect(self, at, size, pc);
			}
			continue;
		}
		if (races_unheard(self, read, bytes, kind))
			races_report(word < at ? at : word, self, pc, kind, read, 0);
		if (written.where & RACES_BYTES & ~bytes)
			it->written_before = written;
		it->written = now;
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

/* The compiler has each file of the program call this before anything else. The first call opens the log and writes the
   program's path, by which race_reports.py finds the names for the places. */
RACES_ENTRY void __tsan_init(void)
{
	const char *log = getenv("RACES_LOG");
	char path[512], program[512];
	int size;
	if (races_self)
		return;
	races_new_thread();
	if (log && *log)
	{
		snprintf(path, sizeof(path), "%s.%ld", log, (long)getpid());
		size = snprintf(races_kept, sizeof(races_kept_line) - RACES_KEPT_AS, "%s-program.%ld", log, (long)getpid());
		if (size < (int)sizeof(races_kept_line) - RACES_KEPT_AS)
			races_kept_size = RACES_KEPT_AS + size + 1;	/* (with the end of the line) */
		races_log = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
	}
	size = readlink("/proc/self/exe", path, sizeof(path) - 1);
	size = snprintf(program, sizeof(program), "races of %.*s\n", size > 0 ? size : 0, path);
	write(races_log, program, size);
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

/* a volatile value that the compiler did not make an atomic one */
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

/* ---- the atomic calls: done in the strictest order, and each is a meeting ---- */

#define RACES_CHANGE(bits, type, name, expression) \
	RACES_ENTRY type __tsan_atomic##bits##_##name(volatile type *at, type value, int order) \
	{ \
		RACES_TAKE(at); \
		RACES_LOOK(at, sizeof(type), RACES_WRITES | RACES_ATOMIC); \
		RACES_GIVE(at); \
		return expression; \
	}
#define RACES_EXCHANGE(bits, type, name) \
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
	RACES_EXCHANGE(bits, type, compare_exchange_strong) \
	RACES_EXCHANGE(bits, type, compare_exchange_weak) \
	RACES_ENTRY type __tsan_atomic##bits##_compare_exchange_val(volatile type *at, type wanted, type value, int order, \
		int otherwise) \
	{ \
		__tsan_atomic##bits##_compare_exchange_strong(at, &wanted, value, order, otherwise); \
		return wanted; \
	}
RACES_ATOMICS(8, uint8_t)
RACES_ATOMICS(16, uint16_t)
RACES_ATOMICS(32, uint32_t)
/* (with the alignment that the processor's own instruction for eight bytes is used at; the platform's is four) */
typedef uint64_t races_eight __attribute__((aligned(8)));
RACES_ATOMICS(64, races_eight)
RACES_ENTRY void __tsan_atomic_thread_fence(int order) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
RACES_ENTRY void __tsan_atomic_signal_fence(int order) { __atomic_signal_fence(__ATOMIC_SEQ_CST); }

/* ---- the C library's calls where threads meet ---- */

/* These have the library's own names, and the system finds the program's before the library's. So a thread is followed too in
   a library that the program loads, and behind a function of a test's own that the linker puts in front of such a call. One
   that has run nothing of the program's is let pass: the graphics driver has a thread for each processor. */

#define RACES_HOST(result, name, parameters) result __real_##name parameters; RACES_OWN result __wrap_##name parameters

typedef int (*races_create)(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
struct races_start { void *(*routine)(void *); void *argument; uint32_t clock[RACES_THREADS]; };

static RACES_OWN void *races_thread_begin(void *data)
{
	struct races_start start = *(struct races_start *)data;
	void *result;
	free(data);
	races_parent = start.clock;
	result = start.routine(start.argument);
	if (races_self)
	{
		RACES_GIVE(pthread_self());
		races_lock();
		races_self->runs = 0;
		races_unlock();
	}
	return result;
}

/* The port starts its threads by a pthread_create of its own (port/link/thread_start.c), which asks the system for the C
   library's: it gets races_thread_create. A program without that file has the weak one below. (A test may have a function in
   the place of dlsym itself.) */
#pragma weak __wrap_dlsym
static int races_thread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
RACES_HOST(void *, dlsym, (void *handle, const char *name))
{
	return strcmp(name, "pthread_create") ? __real_dlsym(handle, name) : (void *)races_thread_create;
}

RACES_OWN __attribute__((weak)) int pthread_create(pthread_t *thread, const pthread_attr_t *attributes,
	void *(*routine)(void *), void *argument)
{
	return races_thread_create(thread, attributes, routine, argument);
}

static RACES_OWN int races_thread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	races_create real = (races_create)__real_dlsym(RTLD_NEXT, "pthread_create");
	struct races_thread *self = races_me();
	struct races_start *start = malloc(sizeof(*start));
	int i, result;
	start->routine = routine;
	start->argument = argument;
	for (i = 0; i < RACES_THREADS; i++)
		start->clock[i] = self->clock[i];
	self->clock[self->number]++;
	result = real(thread, attributes, races_thread_begin, start);
	if (result)
		free(start);
	return result;
}

/* One of the other calls. "call" is the library's; what is done with it for a thread that is followed stands last. */
#define RACES_OVER(name, parameters, arguments, followed) \
	typedef int (*races_##name) parameters; \
	RACES_OWN int name parameters \
	{ \
		static races_##name volatile found; \
		races_##name call = found; \
		if (!call) \
			found = call = (races_##name)__real_dlsym(RTLD_NEXT, #name); \
		if (!races_self && !races_is_program(RACES_PC)) \
			return call arguments; \
		followed \
	}
#define RACES_TAKEN(arguments, at) { int result = call arguments; if (!result) RACES_TAKE(at); return result; }
#define RACES_WAITED(arguments, at) { int result; RACES_GIVE(at); result = call arguments; RACES_TAKE(at); return result; }

RACES_OVER(pthread_join, (pthread_t thread, void **answer), (thread, answer),
	RACES_TAKEN((thread, answer), thread))
RACES_OVER(pthread_mutex_lock, (pthread_mutex_t *mutex), (mutex),
	RACES_TAKEN((mutex), mutex))
RACES_OVER(pthread_mutex_trylock, (pthread_mutex_t *mutex), (mutex),
	RACES_TAKEN((mutex), mutex))
RACES_OVER(pthread_mutex_unlock, (pthread_mutex_t *mutex), (mutex),
	{ RACES_GIVE(mutex); return call(mutex); })
RACES_OVER(pthread_cond_wait, (pthread_cond_t *condition, pthread_mutex_t *mutex), (condition, mutex),
	RACES_WAITED((condition, mutex), mutex))

/* A wait with an end has two names in the C library: the one that ends in 64 is for a program with times of 64 bits, as the
   port is, and the other for one with times of 32, as some of its tests are. (_TIME_BITS is out above: it would make one name
   of the two.) */
#define RACES_OVER_BOTH(name, parameters, arguments, followed) \
	RACES_OVER(name, parameters, arguments, followed) \
	RACES_OVER(__##name##64, parameters, arguments, followed)
RACES_OVER_BOTH(pthread_mutex_timedlock, (pthread_mutex_t *mutex, const struct timespec *until), (mutex, until),
	RACES_TAKEN((mutex, until), mutex))
RACES_OVER_BOTH(pthread_mutex_clocklock, (pthread_mutex_t *mutex, clockid_t clock, const struct timespec *until),
	(mutex, clock, until), RACES_TAKEN((mutex, clock, until), mutex))
RACES_OVER_BOTH(pthread_cond_timedwait, (pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *until),
	(condition, mutex, until), RACES_WAITED((condition, mutex, until), mutex))
RACES_OVER_BOTH(pthread_cond_clockwait, (pthread_cond_t *condition, pthread_mutex_t *mutex, clockid_t clock,
	const struct timespec *until), (condition, mutex, clock, until), RACES_WAITED((condition, mutex, clock, until), mutex))

static RACES_OWN void races_once(void)
{
	pthread_once_t *at = races_once_at;
	races_once_function();
	RACES_GIVE(at);
}
RACES_OVER(pthread_once, (pthread_once_t *once, void (*function)(void)), (once, function),
	{
		int result;
		void (*outer)(void) = races_once_function;
		pthread_once_t *outer_at = races_once_at;
		races_once_function = function;
		races_once_at = once;
		result = call(once, races_once);
		races_once_function = outer;
		races_once_at = outer_at;
		RACES_TAKE(once);
		return result;
	})

/* ---- memory (the linker puts these in front of the host's calls: run.py has their names) ---- */

/* memory that the host hands out has no story yet; what it reads from a file is written by the thread that asks */
#define RACES_FRESH(call, size) \
	{ \
		void *result = call; \
		if (result && result != MAP_FAILED) \
			races_forget((uintptr_t)result, size); \
		return result; \
	}
#define RACES_READ(call, to) \
	{ \
		ssize_t result = call; \
		if (result > 0) \
			RACES_LOOK(to, result, RACES_WRITES); \
		return result; \
	}
RACES_HOST(void *, malloc, (size_t size))
	RACES_FRESH(__real_malloc(size), size)
RACES_HOST(void *, calloc, (size_t count, size_t size))
	RACES_FRESH(__real_calloc(count, size), count * size)
RACES_HOST(void *, realloc, (void *block, size_t size))
	RACES_FRESH(__real_realloc(block, size), size)
RACES_HOST(void *, mmap, (void *at, size_t size, int protection, int flags, int file, off_t offset))
	RACES_FRESH(__real_mmap(at, size, protection, flags, file, offset), size)
RACES_HOST(void *, mmap64, (void *at, size_t size, int protection, int flags, int file, off64_t offset))
	RACES_FRESH(__real_mmap64(at, size, protection, flags, file, offset), size)
RACES_HOST(ssize_t, read, (int file, void *to, size_t size))
	RACES_READ(__real_read(file, to, size), to)
RACES_HOST(ssize_t, pread64, (int file, void *to, size_t size, off64_t offset))
	RACES_READ(__real_pread64(file, to, size, offset), to)

#endif
#endif
