/* Runs the app's game threads and callbacks on stacks below 4 GB.
   Start with port_run to see how the monitor starts the game and joins its workers.
   The monitor keeps its host stack. Even detached game threads stay joinable because
   only a join proves that libc has finished using their stacks.
   port_app_callback handles calls from other threads. The waits at the end of
   the file let sleeping workers check for shutdown. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "../../graphics/graphics_cores.h"
#pragma weak port_cores_before_create /* a test of these files alone draws nothing */
#pragma weak port_cores_after_create
#include <errno.h>
#include <fenv.h>
#include <setjmp.h>
#include <stdlib.h>
#include <sys/mman.h>

static size_t stack_bytes;
size_t port_stack_peak;

enum { shutdown_poll_ms = 100, shutdown_poll_ns = shutdown_poll_ms * 1000000 };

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
static unsigned callback_stacks;
static __thread jmp_buf *exit_point;
int finishing;

/* Return 1 if the stack fits at the requested address with a guard at the bottom.
   Return 0 otherwise. A worker keeps its stack until the join. Keeping stacks
   out of the game's mapping list lets threads start without taking the list lock. */
static int reserve_stack(uintptr_t at, size_t size)
{
	if (!port_reserve_exact(at, size))
		return 0;
	/* Leave the bottom step inaccessible as a guard. */
	if (!mprotect((void *)(at + PORT_STACK_STEP), size - PORT_STACK_STEP, PROT_READ | PROT_WRITE))
		return 1;
	munmap((void *)at, size);
	return 0;
}

static void *stack_take(size_t size)
{
	uintptr_t base = port_find_space(size + PORT_STACK_STEP, reserve_stack);
	if (!base)
		return NULL;
	session->progress.stacks++;
	stack_bytes += size + PORT_STACK_STEP;
	if (stack_bytes > port_stack_peak)
		port_stack_peak = stack_bytes;
	return (void *)(base + PORT_STACK_STEP);
}

static void stack_return(void *stack, size_t size)
{
	munmap((char *)stack - PORT_STACK_STEP, size + PORT_STACK_STEP);
	session->progress.stacks--;
	stack_bytes -= size + PORT_STACK_STEP;
}

/* Jump back to the current worker or callback so it can finish cleanup. */
_Noreturn void port_leave(void)
{
	longjmp(*exit_point, 1);
}

static void *run_worker(void *data)
{
	struct worker *worker = data;
	/* The host may have changed rounding or enabled flush to zero. */
	fesetenv(FE_DFL_ENV);
	jmp_buf here;
	void *answer = NULL;
	exit_point = &here;
	if (!setjmp(here))
		answer = worker->start(worker->data);
	pthread_mutex_lock(&session->lock);
	worker->done = 1;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	return answer;
}

int port_app_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *data)
{
	pthread_attr_t own;
	size_t size = 0;
	int state = PTHREAD_CREATE_JOINABLE, error = EAGAIN;
	struct worker *worker = calloc(1, sizeof(*worker));
	if (!worker)
		return EAGAIN;
	if (attr)
	{
		pthread_attr_getstacksize(attr, &size);
		pthread_attr_getdetachstate(attr, &state);
	}
	worker->size = port_stack_size(size);
	worker->start = start;
	worker->data = data;
	worker->detached = state == PTHREAD_CREATE_DETACHED;

	/* A new thread gets the cores of the one that starts it, and only two threads of the game may be held to the fast ones.
	   This stands outside the session's lock: it can write to the log, which takes that lock. */
	int const restore = port_cores_before_create && port_cores_before_create();
	/* Hold the lock until the new worker is on the list. */
	pthread_mutex_lock(&session->lock);
	if (!finishing && (worker->stack = stack_take(worker->size)) != NULL)
	{
		if (!pthread_attr_init(&own))
		{
			if (!pthread_attr_setstack(&own, worker->stack, worker->size))
				error = pthread_create(thread, &own, run_worker, worker);
			pthread_attr_destroy(&own);
		}
		if (error)
			stack_return(worker->stack, worker->size);
		else
		{
			worker->thread = *thread;
			worker->next = workers;
			workers = worker;
		}
	}
	pthread_mutex_unlock(&session->lock);
	if (restore)
		port_cores_after_create(restore);
	if (error)
	{
		if (!worker->stack && !port_app_finishing())
			port_app_no_room("a low thread stack");
		free(worker);
	}
	return error;
}

static struct worker *find_worker(pthread_t thread)
{
	for (struct worker *worker = workers; worker; worker = worker->next)
		if (pthread_equal(worker->thread, thread))
			return worker;
	return NULL;
}

int port_app_pthread_detach(pthread_t thread)
{
	pthread_mutex_lock(&session->lock);
	struct worker *worker = find_worker(thread);
	if (worker)
		worker->detached = 1;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	return worker ? 0 : ESRCH;
}

/* Joins a worker and releases its stack and record on success.
   The caller holds the session lock on entry and again on return.
   The join drops the lock so run_worker can mark the worker done. */
static int join_worker(struct worker *worker, void **result)
{
	worker->joining = 1;
	pthread_mutex_unlock(&session->lock);
	int error = pthread_join(worker->thread, result);
	pthread_mutex_lock(&session->lock);
	if (error)
	{
		worker->joining = 0;
		return error;
	}
	struct worker **at = &workers;
	while (*at != worker)
		at = &(*at)->next;
	*at = worker->next;
	stack_return(worker->stack, worker->size);
	free(worker);
	pthread_cond_broadcast(&session->changed);
	return 0;
}

int port_app_pthread_join(pthread_t thread, void **answer)
{
	pthread_mutex_lock(&session->lock);
	struct worker *worker = find_worker(thread);
	int error = !worker || worker->joining || worker->detached ? EINVAL : join_worker(worker, answer);
	pthread_mutex_unlock(&session->lock);
	return error;
}

/* Start the game and join finished detached workers. At shutdown,
   join the remaining workers too. Return the session result once all
   workers and temporary callback stacks are gone. */
int port_run(void *(*start)(void *))
{
	pthread_t root;
	if (port_app_pthread_create(&root, NULL, start, NULL))
		return PORT_APP_FAILURE;
	port_app_pthread_detach(root);
	pthread_mutex_lock(&session->lock);
	while (workers || callback_stacks)
	{
		struct worker *worker = workers;
		while (worker && (worker->joining || !worker->done || !(worker->detached || finishing)))
			worker = worker->next;
		if (worker)
			join_worker(worker, NULL);
		else
			pthread_cond_wait(&session->changed, &session->lock);
	}
	pthread_mutex_unlock(&session->lock);
	return session->progress.result;
}

/* Run call(argument) on the stack whose top is top, then restore the old stack.
   Keep the same thread and its thread-local storage. A driver may already hold
   a lock it expects the callback to take recursively.
   Only the native adapter sees argument, which can itself be above 4 GB. */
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
	const size_t size = PORT_STACK_DEFAULT;
	/* Reuse the current stack if it is low and already has an exit point.
	   Otherwise skip the callback during shutdown. */
	if (exit_point && (uintptr_t)&call <= UINT32_MAX)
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
		callback_stacks++;
	pthread_mutex_unlock(&session->lock);
	if (!stack)
	{
		port_app_no_room("a low callback stack");
		port_request_end(PORT_APP_FAILURE);
		return;
	}
	jmp_buf here, *saved = exit_point;
	exit_point = &here;
	if (!setjmp(here))
		port_on_stack(stack + size, call, argument);
	exit_point = saved;
	pthread_mutex_lock(&session->lock);
	stack_return(stack, size);
	callback_stacks--;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
}

/* Leaves the current worker or callback if the game is finishing.
   The host outlives the game, so short waits let sleeping workers check for shutdown.
   Either wait can leave without returning. */
static void leave_if_finishing(void)
{
	if (port_app_finishing())
		port_leave();
}

int port_app_pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *lock)
{
	if (port_app_finishing())
	{
		pthread_mutex_unlock(lock);
		port_leave();
	}
	struct timespec until = port_monotonic_deadline(shutdown_poll_ms);
	int error = pthread_cond_clockwait(condition, lock, CLOCK_MONOTONIC, &until);
	/* The producer may signal after the timeout but before we get
	   the mutex back. Always let the caller check its predicate again. */
	return error == ETIMEDOUT ? 0 : error;
}

int port_app_nanosleep(const struct timespec *t, struct timespec *left)
{
	const struct timespec part = {0, shutdown_poll_ns};
	struct timespec remaining = *t;
	if (t->tv_sec < 0 || t->tv_nsec < 0 || t->tv_nsec >= 1000000000)
		return nanosleep(t, left);
	while (remaining.tv_sec || remaining.tv_nsec > shutdown_poll_ns)
	{
		struct timespec rest;
		leave_if_finishing();
		remaining.tv_nsec -= shutdown_poll_ns;
		if (remaining.tv_nsec < 0)
		{
			remaining.tv_sec--;
			remaining.tv_nsec += 1000000000;
		}
		if (nanosleep(&part, &rest))
		{
			/* The caller retries the entire unslept time. Include
			   the interrupted part as well as all later parts. */
			if (errno == EINTR && left)
			{
				remaining.tv_nsec += rest.tv_nsec;
				remaining.tv_sec += rest.tv_sec + remaining.tv_nsec / 1000000000;
				remaining.tv_nsec %= 1000000000;
				*left = remaining;
			}
			return -1;
		}
	}
	leave_if_finishing();
	return nanosleep(&remaining, left);
}

int port_app_finishing(void)
{
	return __atomic_load_n(&finishing, __ATOMIC_ACQUIRE);
}
