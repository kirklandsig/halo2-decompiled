/* The monitor has a normal host stack. Even a "detached" game thread
   stays joinable here. Only a join proves that libc has finished using
   the thread descriptor at the top of our stack. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "app_calls.h"
#include <errno.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

#define STACKS PORT_STACK_BASE
#define END (STACKS + PORT_STACK_BYTES)
#define STEP 0x10000ul
static char taken[PORT_STACK_BYTES / STEP];

struct worker
{
	pthread_t thread;
	void *(*start)(void *);
	void *data;
	void *stack;
	size_t size;
	int detached, done, joining;
	struct worker *next;
};

static struct worker *workers;
static unsigned borrowed;
static __thread jmp_buf *back;
int finishing;

static void *stack_take(size_t size)
{
	size_t run = 0;
	for (size_t i = 0; i < sizeof(taken); i++)
	{
		run = taken[i] ? 0 : run + 1;
		/* Leave a guard at the foot of each stack. */
		if (run == 1 + size / STEP)
		{
			void *stack = (void *)(STACKS + (i + 2 - run) * STEP);
			if (mprotect(stack, size, PROT_READ | PROT_WRITE))
				break;
			for (size_t j = 0; j < run; j++)
				taken[i - j] = 1;
			session->progress.stacks++;
			return stack;
		}
	}
	return NULL;
}

static void stack_return(void *stack, size_t size)
{
	madvise(stack, size, MADV_DONTNEED);
	mprotect(stack, size, PROT_NONE);
	size_t first = ((uintptr_t)stack - STACKS) / STEP - 1;
	for (size_t i = 0; i <= size / STEP; i++)
		taken[first + i] = 0;
	session->progress.stacks--;
}

_Noreturn void port_leave(void)
{
	longjmp(*back, 1);
}

static void *begin(void *data)
{
	struct worker *w = data;
	jmp_buf here;
	void *answer = NULL;
	back = &here;
	if (!setjmp(here))
		answer = w->start(w->data);
	pthread_mutex_lock(&session->lock);
	w->done = 1;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	return answer;
}

int port_app_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *data)
{
	pthread_attr_t own;
	size_t size = 0;
	int state = PTHREAD_CREATE_JOINABLE, error = EAGAIN;
	struct worker *w = calloc(1, sizeof(*w));
	if (!w)
		return EAGAIN;
	if (attr)
	{
		pthread_attr_getstacksize(attr, &size);
		pthread_attr_getdetachstate(attr, &state);
	}
	w->size = size < 0x20000 || size > 0x400000 ? 0x100000 : (size + STEP - 1) & -STEP;
	w->start = start;
	w->data = data;
	w->detached = state == PTHREAD_CREATE_DETACHED;
	pthread_mutex_lock(&session->lock);
	if (!finishing && (w->stack = stack_take(w->size)) != NULL)
	{
		if (!pthread_attr_init(&own))
		{
			if (!pthread_attr_setstack(&own, w->stack, w->size))
				error = pthread_create(thread, &own, begin, w);
			pthread_attr_destroy(&own);
		}
		if (error)
			stack_return(w->stack, w->size);
		else
		{
			w->thread = *thread;
			w->next = workers;
			workers = w;
		}
	}
	pthread_mutex_unlock(&session->lock);
	if (error)
		free(w);
	return error;
}

static struct worker *find(pthread_t thread)
{
	for (struct worker *w = workers; w; w = w->next)
		if (pthread_equal(w->thread, thread))
			return w;
	return NULL;
}

int port_app_pthread_detach(pthread_t thread)
{
	pthread_mutex_lock(&session->lock);
	struct worker *w = find(thread);
	if (w)
		w->detached = 1;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	return w ? 0 : ESRCH;
}

/* Drop the lock over the join: the thread may still be in begin. */
static int collect(struct worker *w, void **result)
{
	w->joining = 1;
	pthread_mutex_unlock(&session->lock);
	int error = pthread_join(w->thread, result);
	pthread_mutex_lock(&session->lock);
	if (error)
	{
		w->joining = 0;
		return error;
	}
	struct worker **at = &workers;
	while (*at != w)
		at = &(*at)->next;
	*at = w->next;
	stack_return(w->stack, w->size);
	free(w);
	pthread_cond_broadcast(&session->changed);
	return 0;
}

int port_app_pthread_join(pthread_t thread, void **answer)
{
	pthread_mutex_lock(&session->lock);
	struct worker *w = find(thread);
	int error = !w || w->joining || w->detached ? EINVAL : collect(w, answer);
	pthread_mutex_unlock(&session->lock);
	return error;
}

int port_run(void *(*start)(void *))
{
	pthread_t root;
	if (port_app_pthread_create(&root, NULL, start, NULL))
		return 125;
	port_app_pthread_detach(root);
	pthread_mutex_lock(&session->lock);
	while (workers || borrowed)
	{
		struct worker *w = workers;
		while (w && (w->joining || !w->done || !(w->detached || finishing)))
			w = w->next;
		if (w)
			collect(w, NULL);
		else
			pthread_cond_wait(&session->changed, &session->lock);
	}
	pthread_mutex_unlock(&session->lock);
	return session->progress.result;
}

/* A driver may already hold a lock it expects a callback to take
   recursively. Keep the thread and its TLS, change just its stack.
   Only the native adapter sees argument, which can itself be high. */
extern void port_on_stack(void *top, void (*call)(void *), void *argument);
__asm__(
	".text\n"
	"port_on_stack:\n"
	"	stp x29, x30, [sp, #-16]!\n"
	"	mov x29, sp\n"
	"	mov sp, x0\n"
	"	mov x0, x2\n"
	"	blr x1\n"
	"	mov sp, x29\n"
	"	ldp x29, x30, [sp], #16\n"
	"	ret\n");

void port_app_callback(void (*call)(void *), void *argument)
{
	const size_t size = 0x100000;
	if ((uintptr_t)&call >= STACKS && (uintptr_t)&call < END)
	{
		call(argument);
		return;
	}
	pthread_mutex_lock(&session->lock);
	if (finishing)
	{
		pthread_mutex_unlock(&session->lock);
		return;
	}
	char *stack = stack_take(size);
	if (stack)
		borrowed++;
	pthread_mutex_unlock(&session->lock);
	if (!stack)
	{
		port_request_end(125);
		return;
	}
	jmp_buf here, *saved = back;
	back = &here;
	if (!setjmp(here))
		port_on_stack(stack + size, call, argument);
	back = saved;
	pthread_mutex_lock(&session->lock);
	stack_return(stack, size);
	borrowed--;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
}

/* Long-lived workers normally sleep until the process disappears.
   Give them bounded waits instead. Stop only after the low main has
   finished the file, frame and sound drains. */
static void rest(void)
{
	if (__atomic_load_n(&finishing, __ATOMIC_ACQUIRE))
		port_leave();
}

int port_app_pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *lock)
{
	if (__atomic_load_n(&finishing, __ATOMIC_ACQUIRE))
	{
		pthread_mutex_unlock(lock);
		port_leave();
	}
	uint64_t end = port_now() + 100000000;
	struct timespec until = {end / 1000000000, end % 1000000000};
	int error = pthread_cond_clockwait(condition, lock, CLOCK_MONOTONIC, &until);
	/* The producer may signal after the timeout but before we get
	   the mutex back. Always let the caller check its predicate again. */
	return error == ETIMEDOUT ? 0 : error;
}

int port_app_nanosleep(const struct timespec *t, struct timespec *left)
{
	struct timespec part = {0, 100000000};
	uint64_t ns = (uint64_t)t->tv_sec * 1000000000 + t->tv_nsec;
	while (ns > 100000000)
	{
		rest();
		nanosleep(&part, NULL);
		ns -= 100000000;
	}
	rest();
	part.tv_nsec = ns;
	return nanosleep(&part, left);
}

int port_app_finishing(void)
{
	return __atomic_load_n(&finishing, __ATOMIC_ACQUIRE);
}
