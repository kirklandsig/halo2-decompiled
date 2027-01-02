/* port/checks/races_test.c: for port/checks/test.py, a program with values that two threads share, built with races.c. Each
   function below whose name begins with "race_" uses its value in no order, and is to be named with the other thread's one;
   so are the touch_ functions of "at-once", which both threads call. The others keep an order in each way that the port and
   the game have, or reach other bytes than the other thread does, and are to be named nowhere.

   races_test [racing|in-order [LIBRARY]]: LIBRARY is this file built with RACES_TEST_LIBRARY, whose library_count both threads
   call as well. "at-once" has two threads come to each of 32 values at the same moment, once, and then each add to a byte
   of its own beside the other's. "between" has one thread come to a value while the detector is in the middle of its look at
   the other's access to it. "each-instruction" holds a thread after each instruction of such a look in turn. "ending" has many
   threads one after another, each of which begins while the last one is not quite over; all of it is in order.
   With RACES_TEST_OWN_CALLS the program has functions of its own in front of those that start a thread, wait for its end
   and take a mutex, as some of the port's tests do.

   Begin with main and beside, the two threads: each goes through the parts that are in order, and with "racing" through those
   in no order too. main prints what was counted, and races_test.py compares it, but for the last number: that is what the
   reads in no order gave. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <sched.h>
#include <signal.h>
#include <sys/syscall.h>
#include <ucontext.h>
#endif

enum { TIMES = 300 };

#ifdef RACES_TEST_LIBRARY

/* Stands in front of the C library's sleep, as a test's stand-in does. "next" has to be the one after this library: the
   answer 99 says that it is this function itself. */
unsigned int sleep(unsigned int seconds)
{
	unsigned int (*next)(unsigned int) = (unsigned int (*)(unsigned int))dlsym(RTLD_NEXT, "sleep");
	return next == sleep ? 99 : next(seconds);
}

/* adds to a value of the program's, with the program's lock or with none; the program ends where the library finds itself */
void library_count(pthread_mutex_t *lock, int *value)
{
	if (sleep(0) == 99)
		_exit(4);
	for (int i = 0; i < TIMES; i++)
	{
		if (lock)
			pthread_mutex_lock(lock);
		++*value;
		if (lock)
			pthread_mutex_unlock(lock);
	}
}

#else

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int counted, waited_for, answer, made, handed, bare;
static int volatile turn;
static int atomic_turn, behind_atomic;
static int taken, behind_taken;
static struct { bool volatile set, beside; } announced;
static char side_by_side[4];	/* each thread has a byte of its own in the same four */
char block[64], from_file[16];	/* (seen from outside, or the compiler leaves their writes out or makes them smaller) */
int behind_announced;
static int *given;	/* made by main before it starts the thread; the place in it, "made", comes from pthread_once */
static void (*library_count)(pthread_mutex_t *, int *);
static int counted_by_library;

static void make(void) { made = 5; }

#ifdef RACES_TEST_OWN_CALLS
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	return __real_pthread_create(thread, attributes, routine, argument);
}
int __wrap_pthread_join(pthread_t thread, void **answer) { return __real_pthread_join(thread, answer); }
int __real_pthread_mutex_lock(pthread_mutex_t *);
int __wrap_pthread_mutex_lock(pthread_mutex_t *mutex) { return __real_pthread_mutex_lock(mutex); }
#endif

/* ---- in order ---- */

static void count_locked(void)
{
	for (int i = 0; i < TIMES; i++)
	{
		pthread_mutex_lock(&lock);
		counted++;
		pthread_mutex_unlock(&lock);
	}
}

/* two threads take turns at a value by a volatile flag, as the game's file thread and its main one do */
static void take_turns(int mine)
{
	for (int i = 0; i < TIMES; i++)
	{
		while (turn % 2 != mine)
			sched_yield();
		handed++;
		turn = turn + 1;
	}
}

static void take_atomic_turns(int mine)
{
	for (int i = 0; i < TIMES; i++)
	{
		while (__atomic_load_n(&atomic_turn, __ATOMIC_ACQUIRE) % 2 != mine)
			sched_yield();
		behind_atomic++;
		__atomic_fetch_add(&atomic_turn, 1, __ATOMIC_RELEASE);
	}
}

/* a lock that a thread takes by an exchange, or by one that is made only while the lock is free */
static void count_by_exchange(void)
{
	for (int i = 0; i < TIMES; i++)
	{
		int is_free = 0;
		while (i % 2 ? __atomic_exchange_n(&taken, 1, __ATOMIC_ACQUIRE) :
				!__atomic_compare_exchange_n(&taken, &is_free, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			is_free = 0;
		behind_taken++;
		__atomic_store_n(&taken, 0, __ATOMIC_RELEASE);
	}
}

/* The threads meet at a barrier before each turn. They use the value one after the other. */
#ifndef _WIN32
static pthread_barrier_t both_here;
static int behind_barrier;

static void take_barrier_turns(int mine)
{
	for (int i = 0; i < TIMES; i++)
	{
		pthread_barrier_wait(&both_here);
		if (i % 2 == mine)
			behind_barrier++;
	}
}
#endif

static void answer_waiter(void)
{
	pthread_mutex_lock(&lock);
	answer = 42;
	waited_for = 1;
	pthread_cond_signal(&changed);
	pthread_mutex_unlock(&lock);
}

static int wait_for_answer(void)
{
	pthread_mutex_lock(&lock);
	while (!waited_for)
	{
		struct timespec soon;
		clock_gettime(CLOCK_MONOTONIC, &soon);
		soon.tv_sec += 1;
		pthread_cond_clockwait(&changed, &lock, CLOCK_MONOTONIC, &soon);
	}
	pthread_mutex_unlock(&lock);
	return answer;
}

/* memory that one thread gives back and the other gets is another block, though it lies at the same place */
static void use_own_block(void)
{
	for (int i = 0; i < TIMES; i++)
	{
		int volatile *own = malloc(sizeof(int) * 4);
		int *plain = (int *)own;
		memset(plain, i, sizeof(int) * 4);
		free(plain);
	}
}

/* What the C library takes for itself does not come to the detector, and it may take what another thread has just given back.
   (How the one thread tells the other that the block is given back is hidden from the detector, or that would put them in an
   order.) */
static char *given_back, long_text[40000];
static int is_given_back;

__attribute__((disable_sanitizer_instrumentation)) static void hidden_tell(void)
{
	__atomic_store_n(&is_given_back, 1, __ATOMIC_SEQ_CST);
}

__attribute__((disable_sanitizer_instrumentation)) static void hidden_wait(void)
{
	while (!__atomic_load_n(&is_given_back, __ATOMIC_SEQ_CST))
		sched_yield();
}

static void give_block_back(void)
{
	memset(given_back, 'b', sizeof(long_text));
	free(given_back);
	hidden_tell();
}

/* 1 if the library's block lies over the place of the other thread's */
static int use_library_block(void)
{
	char *copy;
	int over_it;
	hidden_wait();
	copy = strdup(long_text);
	over_it = copy < given_back + sizeof(long_text) && given_back < copy + sizeof(long_text);
	memset(copy, 'c', sizeof(long_text));
	free(copy);
	return over_it;
}

/* ---- in no order ---- */

static void race_count(void) { bare++; }
static void race_count_beside(void) { bare++; }
static void race_clear_block(void) { memset(block, 1, sizeof(block)); }
static void race_last_byte(void) { block[sizeof(block) - 1] = 2; }
static void race_read_file(const char *path)
{
	int file = open(path, O_RDONLY);
	if (read(file, from_file, sizeof(from_file)) < 0)
		from_file[0] = 1;
	close(file);
}
static int race_look_at_file(void) { return from_file[3]; }

/* a flag that one thread sets as volatile and the other reads as a plain value: the report must name the flag itself */
static void race_announce(void)
{
	*(bool *)&announced.set = false;	/* (a plain write in the same step: the next one makes it a flag all the same) */
	__asm__ __volatile__("" : : : "memory");
	behind_announced = 7;
	announced.set = true;
}
/* another value in the same four bytes, after the flag */
static void write_beside_flag(void) { *(bool *)&announced.beside = true; }
static int race_read_flag(void) { return *(bool *)&announced.set; }
static int read_behind_flag(void)
{
	while (!race_read_flag())
		sched_yield();
	return behind_announced;
}

/* Four bytes that the one thread comes to more than once, with no meeting in between (come_first), and then the other thread
   (come_second). What the detector keeps of the four bytes must still tell of each access that is in no order. */
union four { int all; short half[2]; char each[4]; };
static union four read_whole, read_by_bytes, read_alone, written_alone;
union four written_again;	/* (seen from outside, or the compiler leaves out the writes that nobody reads) */
static int plain_then_atomic, atomic_then_plain;
size_t no_bytes, all_bytes = 4;	/* (seen from outside, or the compiler leaves out the copy of none, and the loop) */
int read_first;	/* what come_first read (seen from outside too) */

static int race_read_all_four(void) { return read_whole.all; }
static int read_one_of_four(void) { return read_whole.each[0]; }
static void race_write_last_of_four(void) { read_whole.each[3] = 1; }

static int race_read_each_of_four(void)
{
	int sum = 0;
	for (size_t i = 0; i < all_bytes; i++)
		sum += read_by_bytes.each[i];
	return sum;
}
static void race_write_first_of_four(void) { read_by_bytes.each[0] = 1; }

static int read_atomic(int *value) { return __atomic_load_n(value, __ATOMIC_ACQUIRE); }
static int race_read_plain_first(void) { return plain_then_atomic; }
static void race_store_after_atomic(void) { __atomic_store_n(&plain_then_atomic, 1, __ATOMIC_RELEASE); }
static int race_read_plain_last(void) { return atomic_then_plain; }
static void race_store_after_plain(void) { __atomic_store_n(&atomic_then_plain, 1, __ATOMIC_RELEASE); }

static int race_read_then_empty_copy(void) { return read_alone.all; }
static void race_write_after_copy(void) { read_alone.each[2] = 1; }
static void race_write_then_empty_copy(void) { written_alone.each[0] = 1; }
static void write_second_byte(void) { written_alone.each[1] = 1; }
static int race_read_after_copy(void) { return written_alone.each[0]; }
/* a copy of no bytes from the middle of one four to the middle of another: an access to neither */
static void copy_nothing(void) { memcpy(&written_alone.each[1], &read_alone.each[1], no_bytes); }

/* the first byte is written again after another one: that is the last write but one when the other thread has written its byte */
static void race_write_first_again(void) { written_again.each[0] = 1; }
static void write_third_byte(void) { written_again.each[2] = 1; }
static void write_fourth_byte(void) { written_again.each[3] = 1; }
static int race_read_written_again(void) { return written_again.each[0]; }

static void come_first(void)
{
	read_first = race_read_all_four();
	read_first += read_one_of_four();
	read_first += race_read_each_of_four();
	read_first += race_read_plain_first();
	read_first += read_atomic(&plain_then_atomic);
	read_first += read_atomic(&atomic_then_plain);
	read_first += race_read_plain_last();
	read_first += race_read_then_empty_copy();
	race_write_then_empty_copy();
	write_second_byte();
	race_write_first_again();
	write_third_byte();
	race_write_first_again();
}

static int come_second(void)
{
	race_write_last_of_four();
	race_write_first_of_four();
	race_store_after_atomic();
	race_store_after_plain();
	copy_nothing();
	race_write_after_copy();
	write_fourth_byte();
	return race_read_after_copy() + race_read_written_again();
}

/* ---- at the same moment ---- */

/* These make a function for each of 32 values, which writes it or reads it: touch_10 to touch_17, and so on up to touch_47. A
   report names functions, so each value has one of its own. (None does both: a thread's own read takes the place of the other
   thread's in what the detector keeps.) */
#define TOUCH(number) static int touch_##number(bool writes) { return writes ? (at_once[number * 16] = 1) : at_once[number * 16]; }
#define TOUCH_NAME(number) touch_##number,
#define EIGHT(row, what) what(row##0) what(row##1) what(row##2) what(row##3) what(row##4) what(row##5) what(row##6) what(row##7)
#define EVERY_TOUCH(what) EIGHT(1, what) EIGHT(2, what) EIGHT(3, what) EIGHT(4, what)
int at_once[48 * 16];	/* (each in a line of the processor's cache of its own) */
EVERY_TOUCH(TOUCH)
static int (*const touches[])(bool) = {EVERY_TOUCH(TOUCH_NAME)};
static int arrived[2];

/* Returns when both threads have come to the value of this number. mine: which of the two is calling, 0 or 1. The function
   is hidden from the detector, which may not see the two meet. */
__attribute__((disable_sanitizer_instrumentation)) static void arrive_together(int mine, int number)
{
	__atomic_store_n(&arrived[mine], number, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&arrived[!mine], __ATOMIC_SEQ_CST) < number)
		;
}

/* Each of the two threads adds to a byte of its own in the same four, over and over: that is in order. The detector's marks on
   the four bytes change all the time meanwhile, and one that is read as another takes its place may not pass for a third.
   (Each thread takes a mutex that only it uses: so its steps go on.) */
static char own_bytes[4];
static pthread_mutex_t own_locks[2] = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER};
static void add_to_first(void) { own_bytes[0]++; }
static void add_to_second(void) { own_bytes[1]++; }
static void add_side_by_side(int mine)
{
	for (int i = 0; i < 1000 * TIMES; i++)
	{
		if (mine)
			add_to_second();
		else
			add_to_first();
		if (i % 8 == 0)
		{
			pthread_mutex_lock(&own_locks[mine]);
			pthread_mutex_unlock(&own_locks[mine]);
		}
	}
}

/* what each of the two threads of "at-once" does: main has no argument */
static void *touch_all(void *other)
{
	const int mine = other != NULL, count = sizeof(touches) / sizeof(touches[0]);
	int seen = 0;
	for (int i = 0; i < count; i++)
	{
		arrive_together(mine, i + 1);
		seen += touches[i](i / 8 != 2 + mine);	/* (in the third and in the fourth row one of the two reads) */
	}
	arrive_together(mine, count + 1);
	add_side_by_side(mine);
	return (void *)seen;
}

/* ---- in the middle of a look ---- */

#ifndef _WIN32
/* Seven cases, each at four bytes of its own. The one thread runs "held", and while the detector is in the middle of its look at
   that access the other one runs "meanwhile". A report makes the middle: the write below holds the thread that writes it.
   "before", which the other thread runs first, is what the report is of. In each case one of the two threads has a mark there
   from the same step already, at another byte, and that may not pass for one at the byte that both reach. */
static union four between[7];
static int write_byte(int number, int byte) { return between[number].each[byte] = 1; }
#define BETWEEN(name, before, held, meanwhile) \
	static int race_before_##name(void) { return before; } \
	static int race_held_##name(void) { return held; } \
	static int race_meanwhile_##name(void) { return meanwhile; }
/* the other thread comes back to the four bytes */
BETWEEN(back_to_write, between[0].each[0] = 1, between[0].half[0], between[0].each[1] = 1)
BETWEEN(back_to_read, between[1].each[0], between[1].half[0] = 1, between[1].each[1])
/* the held one comes back itself */
BETWEEN(own_write, between[2].each[3] = 1, (between[2].each[0] = 1, between[2].half[1] = 1), between[2].each[2] = 1)
BETWEEN(own_read, between[3].each[3] = 1, (read_first = between[3].each[0], between[3].half[1]), between[3].each[2] = 1)
/* the other thread comes back twice, the second time at a byte that the held one does not reach: then the mark of the first
   time is not the last write's any more, but that of the write before it */
BETWEEN(two_for_read, between[4].each[1] = 1, between[4].half[0], (between[4].each[0] = 1, write_byte(4, 3)))
BETWEEN(two_for_write, between[5].each[1] = 1, between[5].half[0] = 1, (between[5].each[0] = 1, write_byte(5, 3)))
/* the same where the last write was at another byte than the held one, which so makes it the write before it */
BETWEEN(two_and_moved, (between[6].each[1] = 1, write_byte(6, 2)), between[6].half[0] = 1,
	(between[6].each[0] = 1, write_byte(6, 3)))
#define BETWEEN_PARTS(name) {race_before_##name, race_held_##name, race_meanwhile_##name},
static const struct { int (*before)(void), (*held)(void), (*meanwhile)(void); } between_parts[] = {
	BETWEEN_PARTS(back_to_write) BETWEEN_PARTS(back_to_read) BETWEEN_PARTS(own_write) BETWEEN_PARTS(own_read)
	BETWEEN_PARTS(two_for_read) BETWEEN_PARTS(two_for_write) BETWEEN_PARTS(two_and_moved)};
enum { HOLD_NEXT = 1, HOLDS, LET_GO };
static int hold;	/* one of these, or 0: nobody is to be held */

/* in the place of the C library's, for the detector's reports too: holds the thread that writes next when hold says so */
__attribute__((disable_sanitizer_instrumentation)) ssize_t write(int file, const void *from, size_t size)
{
	int next = HOLD_NEXT;
	if (__atomic_compare_exchange_n(&hold, &next, HOLDS, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		while (__atomic_load_n(&hold, __ATOMIC_SEQ_CST) == HOLDS)
			sched_yield();
	return syscall(SYS_write, file, from, size);
}

__attribute__((disable_sanitizer_instrumentation)) static void set_hold(int now) { __atomic_store_n(&hold, now, __ATOMIC_SEQ_CST); }

__attribute__((disable_sanitizer_instrumentation)) static void wait_for_hold(void)
{
	while (__atomic_load_n(&hold, __ATOMIC_SEQ_CST) < HOLDS)
		sched_yield();
}

/* The two threads of these cases. Main is the one that is held; the other one has an argument. */
static void *come_between(void *other)
{
	const int mine = other != NULL;
	int seen = 0;
	for (int i = 0; i < (int)(sizeof(between_parts) / sizeof(between_parts[0])); i++)
	{
		if (other)
			seen += between_parts[i].before();
		else
			set_hold(HOLD_NEXT);
		arrive_together(mine, 2 * i + 1);
		if (other)
		{
			wait_for_hold();
			seen += between_parts[i].meanwhile();
		}
		else
			seen += between_parts[i].held();
		set_hold(LET_GO);	/* (main says so as well: with no report nobody was held, and the other one would wait on) */
		arrive_together(mine, 2 * i + 2);
	}
	return (void *)seen;
}
#endif

/* ---- after each instruction of a look ---- */

#ifndef _WIN32
/* Main comes to a byte and is held in the middle of that, while the other thread comes to the same four bytes twice: the first
   time after so many instructions of main's, the second time after one more. With each four bytes main is held one instruction
   later, until its access is over sooner. Two cases:

   to and fro: the other thread writes two bytes in turn, in one step, and main writes a third. The marks of the other one
   have the same first half then, and half of one with half of main's may not pass for a mark. All of it is in order.
   flag: the other thread sets a flag and then writes the byte that main is writing (which is a race). Then main reads the flag,
   and what was written before it. If main brought back the older mark of the flag's byte, the detector would no longer know it
   for a flag, and would tell of what lies behind it. */
enum { MOST_INSTRUCTIONS = 4000, TRAP_AFTER_EACH = 0x100 };	/* (the second is a bit of the processor's own flags) */
union four stepped[MOST_INSTRUCTIONS], beside_flag[MOST_INSTRUCTIONS];	/* (seen from outside, as written_again is) */
static int behind_flag[MOST_INSTRUCTIONS];

static void write_to(int number) { stepped[number].each[0] = 1; }
static void write_fro(int number) { stepped[number].each[2] = 1; }
static void write_between(int number) { stepped[number].each[1] = 1; }

static void clear_flag(int number) { beside_flag[number].each[0] = 0; }
static void race_set_flag(int number)
{
	behind_flag[number] = 7;
	__atomic_store_n(&beside_flag[number].each[0], 1, __ATOMIC_RELEASE);
}
static void race_write_after_flag(int number) { beside_flag[number].each[1] = 1; }
static void race_write_beside_flag(int number) { beside_flag[number].each[1] = 2; }
static int race_look_at_flag(int number) { return beside_flag[number].each[0]; }
static void look_behind_flag(int number)
{
	if (race_look_at_flag(number))
		read_first = behind_flag[number];
}

/* what the other thread does first, what main is held in, what the other one does meanwhile, and what main does then */
static const struct { void (*before)(int), (*held)(int), (*meanwhile[2])(int), (*then)(int); } stepped_parts[] = {
	{write_to, write_between, {write_fro, write_to}, write_between},
	{clear_flag, race_write_beside_flag, {race_set_flag, race_write_after_flag}, look_behind_flag}};
static int part, number;	/* which of these it is, and at which four bytes */
static volatile int instructions_left, times_come;	/* until main is held; how often the other one came meanwhile */
static void (*wanted)(int);	/* what main waits for the other thread to do, NULL when that is done */

__attribute__((disable_sanitizer_instrumentation)) static void have_other_do(void (*what)(int))
{
	__atomic_store_n(&wanted, what, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&wanted, __ATOMIC_SEQ_CST))
		sched_yield();
}

static void do_no_more(int number) {}

__attribute__((disable_sanitizer_instrumentation)) static void *do_what_is_wanted(void *unused)
{
	void (*what)(int) = NULL;
	while (what != do_no_more)
	{
		while (!(what = __atomic_load_n(&wanted, __ATOMIC_SEQ_CST)))
			sched_yield();
		what(number);
		__atomic_store_n(&wanted, NULL, __ATOMIC_SEQ_CST);
	}
	return NULL;
}

/* The system calls this on main after each of its instructions, until the other thread has come twice. */
__attribute__((disable_sanitizer_instrumentation)) static void after_instruction(int signal, siginfo_t *what, void *context)
{
	greg_t *flags = &((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL];
	if (instructions_left)
		instructions_left--;
	else
		have_other_do(stepped_parts[part].meanwhile[times_come++]);
	*flags = times_come < 2 ? *flags | TRAP_AFTER_EACH : *flags & ~TRAP_AFTER_EACH;
}

/* Runs the cases. Returns whether main was held after every instruction of its access in each of them. */
__attribute__((disable_sanitizer_instrumentation)) static bool hold_after_each(void)
{
	bool over = true;	/* the access was over before main could be held: it has no more instructions */
	sigaction(SIGTRAP, &(struct sigaction){.sa_sigaction = after_instruction, .sa_flags = SA_SIGINFO}, NULL);
	for (part = 0; over && part < (int)(sizeof(stepped_parts) / sizeof(stepped_parts[0])); part++)
		for (number = 0, over = false; number < MOST_INSTRUCTIONS && !over; number++)
		{
			have_other_do(stepped_parts[part].before);
			instructions_left = number;
			times_come = 0;
			raise(SIGTRAP);	/* (from here on after_instruction is called) */
			stepped_parts[part].held(number);
			over = !times_come;
			while (times_come < 2)
				;	/* (the instructions that are left pass here) */
			stepped_parts[part].then(number);
		}
	have_other_do(do_no_more);
	return over;
}
#endif

/* ---- a thread that begins while another ends ---- */

#ifndef _WIN32
enum { MOST_ENDING = 8 };
static pthread_key_t kept;
static int ended, last_steps, gone;

__attribute__((disable_sanitizer_instrumentation)) static void hidden_gone(void) { __atomic_fetch_add(&gone, 1, __ATOMIC_SEQ_CST); }

/* Returns when fewer than MOST_ENDING of the threads begun are still ending: the detector has numbers for 32 at once. Hidden from
   the detector, which would take it for an order. */
__attribute__((disable_sanitizer_instrumentation)) static void hidden_wait_for_room(int begun)
{
	while (begun - __atomic_load_n(&gone, __ATOMIC_SEQ_CST) >= MOST_ENDING)
		sched_yield();
}

/* Keeps a thread going for a while after its own function has returned, so that the next one begins before this one is over.
   The C library calls it for the value that the thread has kept. */
static void let_go(void *value)
{
	(void)value;
	for (int i = 0; i < 20 * TIMES; i++)
		__atomic_fetch_add(&last_steps, 1, __ATOMIC_RELAXED);
	hidden_gone();
}

static void *count_and_end(void *value)
{
	pthread_setspecific(kept, value);
	count_locked();
	pthread_mutex_lock(&lock);
	ended++;
	pthread_cond_signal(&changed);
	pthread_mutex_unlock(&lock);
	return NULL;
}

static void begin_as_others_end(void)
{
	pthread_key_create(&kept, let_go);
	for (int i = 0; i < TIMES; i++)
	{
		pthread_t thread;
		hidden_wait_for_room(i);
		pthread_create(&thread, NULL, count_and_end, &kept);
		pthread_detach(thread);
		pthread_mutex_lock(&lock);
		while (ended <= i)
			pthread_cond_wait(&changed, &lock);
		pthread_mutex_unlock(&lock);
	}
}
#endif

/* The second thread, beside main. file_to_race: NULL for the parts in order alone. Otherwise the parts in no order follow,
   and it is the path of a file for race_read_file. */
static void *beside(void *file_to_race)
{
	int racing = file_to_race != NULL;
	give_block_back();
	pthread_once(&once, make);
	given[made]++;
	side_by_side[0]++;
	count_locked();
	take_turns(1);
	take_atomic_turns(1);
	count_by_exchange();
#ifndef _WIN32
	take_barrier_turns(1);
#endif
	answer_waiter();
	use_own_block();
	if (library_count)
		library_count(racing ? NULL : &lock, &counted_by_library);
	if (racing)
	{
		race_count_beside();
		race_clear_block();
		race_read_file(file_to_race);
		race_announce();
		write_beside_flag();
		come_first();
		arrive_together(1, 1);
	}
	return NULL;
}

int main(int count, char **words)
{
	pthread_t thread;
	int racing = count > 1 && !strcmp(words[1], "racing"), seen, over_it, looked = 0;
	if (count > 1 && !strcmp(words[1], "at-once"))
	{
		pthread_create(&thread, NULL, touch_all, words);
		touch_all(NULL);
		pthread_join(thread, NULL);
		return 0;
	}
#ifndef _WIN32
	if (count > 1 && !strcmp(words[1], "between"))
	{
		pthread_create(&thread, NULL, come_between, words);
		come_between(NULL);
		pthread_join(thread, NULL);
		return 0;
	}
	if (count > 1 && !strcmp(words[1], "each-instruction"))
	{
		bool held;
		pthread_create(&thread, NULL, do_what_is_wanted, NULL);
		held = hold_after_each();
		pthread_join(thread, NULL);
		return held ? 0 : 1;
	}
	if (count > 1 && !strcmp(words[1], "ending"))
	{
		begin_as_others_end();
		return 0;
	}
#endif
	if (count > 2)
	{
		void *library = dlopen(words[2], RTLD_NOW);
		if (!library)
			return 2;
		library_count = dlsym(library, "library_count");
	}
	for (int i = 0; i < 40; i++)	/* more threads one after another than there are numbers for */
	{
		pthread_create(&thread, NULL, (void *(*)(void *))use_own_block, NULL);
		pthread_join(thread, NULL);
	}
#ifndef _WIN32
	pthread_barrier_init(&both_here, NULL, 2);
#endif
	given = calloc(8, sizeof(int));
	given_back = malloc(sizeof(long_text));
	memset(long_text, 'a', sizeof(long_text) - 1);
	pthread_create(&thread, NULL, beside, racing ? words[0] : NULL);	/* (its own file is one that is there) */
	over_it = use_library_block();
	pthread_once(&once, make);
	side_by_side[1]++;
	count_locked();
	take_turns(0);
	take_atomic_turns(0);
	count_by_exchange();
#ifndef _WIN32
	take_barrier_turns(0);
#endif
	seen = wait_for_answer();
	use_own_block();
	if (library_count)
		library_count(racing ? NULL : &lock, &counted_by_library);
	if (racing)
	{
		race_count();
		race_last_byte();
		/* (a tenth of a second, for the other thread's writes to come first: a report has the address of the later access) */
		nanosleep(&(struct timespec){0, 100000000}, NULL);
		looked = race_look_at_file() + read_behind_flag();
		arrive_together(0, 1);
		looked += come_second();
	}
	pthread_join(thread, NULL);
	printf("%d %d %d %d %d %d %d %d\n", counted, handed, behind_atomic, behind_taken, seen, given[made], over_it, looked);
	return 0;
}

#endif
