/* port/checks/races_test.c: for port/checks/test.py, a program with values that two threads share, built with races.c. Each
   function below whose name begins with "race_" uses its value in no order, and is to be named with the other thread's one;
   so are the touch_ functions of "at-once", which both threads call. The others keep an order in each way that the
   port and
   the game have, and are to be named nowhere.

   races_test [racing|in-order [LIBRARY]]: LIBRARY is this file built with RACES_TEST_LIBRARY, whose library_count
   both threads
   call as well. "at-once" has two threads come to each of 32 values at the same moment, once, and nothing else. "ending"
   has many threads one after another, each of which begins while the last one is not quite over; all of it is in order.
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
#endif

enum { TIMES = 300 };

#ifdef RACES_TEST_LIBRARY

/* Stands in front of the C library's sleep, as a test's stand-in does. "next" has to be the one after this library:
   the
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

/* ---- at the same moment ---- */

/* These make a function for each of 32 values, which adds one to it: touch_10 to touch_17, and so on up to touch_47.
   A report
   names functions, so each value has one of its own. */
#define TOUCH(number) static void touch_##number(void) { at_once[number * 16]++; }
#define TOUCH_NAME(number) touch_##number,
#define EIGHT(row, what) what(row##0) what(row##1) what(row##2) what(row##3) what(row##4) what(row##5) what(row##6) what(row##7)
#define EVERY_TOUCH(what) EIGHT(1, what) EIGHT(2, what) EIGHT(3, what) EIGHT(4, what)
int at_once[48 * 16];	/* (each in a line of the processor's cache of its own) */
EVERY_TOUCH(TOUCH)
static void (*const touches[])(void) = {EVERY_TOUCH(TOUCH_NAME)};
static int arrived[2];

/* Returns when both threads have come to the value of this number. mine: which of the two is calling, 0 or 1. The function
   is hidden from the detector, which may not see the two meet. */
__attribute__((disable_sanitizer_instrumentation)) static void arrive_together(int mine, int number)
{
	__atomic_store_n(&arrived[mine], number, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&arrived[!mine], __ATOMIC_SEQ_CST) < number)
		;
}

static void *touch_all(void *mine)
{
	for (int i = 0; i < (int)(sizeof(touches) / sizeof(touches[0])); i++)
	{
		arrive_together(mine != NULL, i + 1);
		touches[i]();
	}
	return NULL;
}

/* ---- a thread that begins while another ends ---- */

#ifndef _WIN32
static pthread_key_t kept;
static int ended, last_steps;

/* Keeps a thread going for a while after its own function has returned, so that the next one begins before this one is over.
   The C library calls it for the value that the thread has kept. */
static void let_go(void *value)
{
	(void)value;
	for (int i = 0; i < 20 * TIMES; i++)
		__atomic_fetch_add(&last_steps, 1, __ATOMIC_RELAXED);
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
	}
	pthread_join(thread, NULL);
	printf("%d %d %d %d %d %d %d\n", counted, handed, behind_atomic, seen, given[made], over_it, looked);
	return 0;
}

#endif
