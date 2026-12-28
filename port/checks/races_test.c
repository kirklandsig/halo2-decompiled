/* port/checks/races_test.c: for port/checks/test.py, a program with values that two threads share, built with races.c. Each
   function below whose name begins with "race_" uses its value in no order, and is to be named with the other thread's one;
   the others keep an order in each way that the port and the game have, and are to be named nowhere.

   races_test [racing|in-order [LIBRARY]]: LIBRARY is this file built with RACES_TEST_LIBRARY, whose one function both threads
   call as well. "at-once" has two threads come to each of 32 values at the same moment, once, and nothing else.
   With RACES_TEST_OWN_CALLS the program has functions of its own in front of those that start a thread, wait for its end
   and take a mutex, as some of the port's tests do. */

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

/* stands in front of the C library's, as a test's stand-in does: "next" has to be the one behind this library */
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
static char side_by_side[4];
char block[64], from_file[16];	/* (seen from outside, or the compiler leaves their writes out or makes them smaller) */
int behind_announced;
static int *given;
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

/* a flag that one thread sets as volatile and the other reads as a plain value: the flag is named, not what lies behind it */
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

#define TOUCH(number) static void touch_##number(void) { at_once[number * 16]++; }
#define TOUCH_NAME(number) touch_##number,
#define EIGHT(row, what) what(row##0) what(row##1) what(row##2) what(row##3) what(row##4) what(row##5) what(row##6) what(row##7)
#define EVERY_TOUCH(what) EIGHT(1, what) EIGHT(2, what) EIGHT(3, what) EIGHT(4, what)
int at_once[48 * 16];	/* (each in a line of the processor's cache of its own) */
EVERY_TOUCH(TOUCH)
static void (*const touches[])(void) = {EVERY_TOUCH(TOUCH_NAME)};
static int arrived[2];

/* (the detector may not see the two meet) */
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

static void *beside(void *argument)
{
	int racing = argument != NULL;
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
		race_read_file(argument);
		race_announce();
		write_beside_flag();
	}
	return NULL;
}

int main(int count, char **words)
{
	pthread_t thread;
	int racing = count > 1 && !strcmp(words[1], "racing"), seen, looked = 0;
	if (count > 1 && !strcmp(words[1], "at-once"))
	{
		pthread_create(&thread, NULL, touch_all, words);
		touch_all(NULL);
		pthread_join(thread, NULL);
		return 0;
	}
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
	pthread_create(&thread, NULL, beside, racing ? words[0] : NULL);	/* (its own file is one that is there) */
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
		nanosleep(&(struct timespec){0, 100000000}, NULL);
		looked = race_look_at_file() + read_behind_flag();
	}
	pthread_join(thread, NULL);
	printf("%d %d %d %d %d %d\n", counted, handed, behind_atomic, seen, given[made], looked);
	return 0;
}

#endif
