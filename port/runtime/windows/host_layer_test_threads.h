/* port/runtime/windows/host_layer_test_threads.h: part of the host layer's test
   (host_layer_test.c): threads, mutexes, conditions, waits, and the time that each
   thread has worked.

   Four headings part it: one mutex and one condition, waits with an end, a thread's
   processor time, many threads at once. main in host_layer_test.c calls the test_
   functions. The routines their threads run stand above them. */

/* ---- one mutex and one condition between two threads ---- */

static pthread_mutex_t g_recursive_guard = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_cond_t g_ready = PTHREAD_COND_INITIALIZER;
static int g_stage, g_try_result = -1;

static void *try_from_another_thread(void *argument)
{
	g_try_result = pthread_mutex_trylock(&g_recursive_guard);
	if (g_try_result == 0)
		pthread_mutex_unlock(&g_recursive_guard);
	return (char *)argument + 1;
}

static void test_mutex(void)
{
	pthread_t thread;
	void *result = NULL;
	int made;
	char mark[2];
	TEST_CHECK("pthread_mutex_trylock", "takes a free mutex", pthread_mutex_trylock(&g_recursive_guard) == 0);
	TEST_CHECK("pthread_mutex_trylock", "its owner takes a recursive mutex again",
		pthread_mutex_trylock(&g_recursive_guard) == 0 && pthread_mutex_unlock(&g_recursive_guard) == 0);
	made = pthread_create(&thread, NULL, try_from_another_thread, mark) == 0;
	TEST_CHECK("pthread_join", "returns the routine's result when it has ended",
		made && pthread_join(thread, &result) == 0 && result == (void *)(mark + 1));
	TEST_CHECK("pthread_mutex_trylock", "is refused (EBUSY) while another thread holds the mutex", g_try_result == EBUSY);
	pthread_mutex_unlock(&g_recursive_guard);
	made = pthread_create(&thread, NULL, try_from_another_thread, mark) == 0;
	TEST_CHECK("pthread_mutex_trylock", "and succeeds once it is free", made && pthread_join(thread, NULL) == 0 && g_try_result == 0);
}

static void *wake_the_waiter(void *argument)
{
	(void)argument;
	pthread_mutex_lock(&g_guard);
	g_stage = 1;
	pthread_cond_signal(&g_ready);
	pthread_mutex_unlock(&g_guard);
	return NULL;
}

/* a condition from a static initializer, and a thread detached after its start */
static void test_condition(void)
{
	pthread_t thread;
	int made;
	pthread_mutex_lock(&g_guard);
	made = pthread_create(&thread, NULL, wake_the_waiter, NULL) == 0;
	TEST_CHECK("pthread_detach", "detaches a running thread", made && pthread_detach(thread) == 0);
	while (made && !g_stage)
		pthread_cond_wait(&g_ready, &g_guard);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_cond_wait", "a statically initialized condition wakes its waiter", g_stage == 1);
}

/* ---- waits with an end ---- */

/* Check that a wait on a condition nobody signals, with a deadline 60 ms
   from now, says ETIMEDOUT only once that time has come. A wake without a
   signal may come before it. The strict system ends waits early, so there
   at least one such wake must come. */
static void test_timed_wait(void)
{
	struct timespec deadline = wait_deadline(CLOCK_REALTIME);
	int result, early = 0, past;
	pthread_mutex_lock(&g_guard);
	while ((result = pthread_cond_timedwait(&g_ready, &g_guard, &deadline)) == 0 && early < 1000)
		early++;
	past = is_past(CLOCK_REALTIME, &deadline);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_cond_timedwait", "says the time is up only when it is", result == ETIMEDOUT && past);
#ifdef PORT_STRICT_SYSTEM
	TEST_CHECK("pthread_cond_timedwait", "a wait the system ends early is a wake without a signal", early >= 1);
#endif
}

/* Try to lock the mutex the caller holds. Set the caller's integer
   to true if the attempt times out and the steady clock has reached
   the deadline. The steady and real-time clocks are far apart.
   A wait that confuses them ends at once or waits indefinitely. */
static void *lock_held(void *argument)
{
	struct timespec deadline = wait_deadline(CLOCK_MONOTONIC);
	int result = pthread_mutex_clocklock(&g_guard, CLOCK_MONOTONIC, &deadline);
	*(int *)argument = result == ETIMEDOUT && is_past(CLOCK_MONOTONIC, &deadline);
	if (result == 0)
		pthread_mutex_unlock(&g_guard);
	return NULL;
}

static void test_steady_waits(void)
{
	struct timespec deadline = wait_deadline(CLOCK_MONOTONIC);
	pthread_t thread;
	int result, wakes = 0, timed_out = 0;
	pthread_mutex_lock(&g_guard);
	while ((result = pthread_cond_clockwait(&g_ready, &g_guard, CLOCK_MONOTONIC, &deadline)) == 0 && wakes < 1000)
		wakes++;
	TEST_CHECK("pthread_cond_clockwait", "waits by the steady clock", result == ETIMEDOUT && is_past(CLOCK_MONOTONIC, &deadline));
	if (pthread_create(&thread, NULL, lock_held, &timed_out) == 0)
		pthread_join(thread, NULL);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_mutex_clocklock", "waits by the steady clock for a mutex another thread has", timed_out);
	deadline = wait_deadline(CLOCK_MONOTONIC);
	TEST_CHECK("pthread_mutex_clocklock", "takes a free one",
		pthread_mutex_clocklock(&g_guard, CLOCK_MONOTONIC, &deadline) == 0 && pthread_mutex_unlock(&g_guard) == 0);
}

/* a sleep is never shorter than asked */
static void test_sleeps(void)
{
	int i, shorter = 0;
	for (i = 0; i < 12; i++)
	{
		struct timespec from, to, wait = {0, (i % 4 * 3 + 2) * 1000000L};
		long long slept;
		clock_gettime(CLOCK_MONOTONIC, &from);
		nanosleep(&wait, NULL);
		clock_gettime(CLOCK_MONOTONIC, &to);
		slept = (to.tv_sec - from.tv_sec) * 1000000000LL + (to.tv_nsec - from.tv_nsec);
		shorter += slept < wait.tv_nsec;
	}
	TEST_CHECK("nanosleep", "never ends before its time (12 sleeps of 2 to 11 ms)", shorter == 0);
}

/* ---- a thread's processor time ---- */

static pthread_mutex_t g_clock_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_clock_changed = PTHREAD_COND_INITIALIZER;
/* how far the busy thread is: at work (0), its work done, let go, or ending */
enum { BUSY_WORKED = 1, BUSY_MAY_END, BUSY_ENDING };
static int g_clock_stage;
/* the busy thread's own clock once its work was done, in seconds */
static double g_clock_own;
/* 1: the sleeping thread's clock has been read, so it may end */
static int g_idle_read;
static volatile unsigned long g_spin;

/* a clock's time in seconds, or -1 when it cannot be read */
static double clock_seconds(clockid_t clock)
{
	struct timespec now;
	if (clock_gettime(clock, &now) != 0)
		return -1.0;
	return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

/* Work for AMOUNT seconds of processor time, checking the 20 s limit between
   batches. Return the last processor time reading, or -1 if that read fails. */
static double work_for(double amount)
{
	double start = clock_seconds(CLOCK_MONOTONIC), from = clock_seconds(CLOCK_THREAD_CPUTIME_ID), now;
	do
	{
		int i;
		for (i = 0; i < 100000; i++)
			g_spin++;
		now = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	} while (from >= 0 && now >= 0 && now - from < amount && clock_seconds(CLOCK_MONOTONIC) - start < 20.0);
	return now;
}

/* Try to spend 0.2 s of processor time in work_for, report the reading
   and wait to be let go. */
static void *work_then_wait(void *argument)
{
	double own = work_for(0.2);
	(void)argument;
	pthread_mutex_lock(&g_clock_guard);
	g_clock_own = own;
	g_clock_stage = BUSY_WORKED;
	pthread_cond_broadcast(&g_clock_changed);
	while (g_clock_stage < BUSY_MAY_END)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	g_clock_stage = BUSY_ENDING;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

/* Sleeps for 0.4 s, then waits asleep until let_idle_thread_end sets
   g_idle_read. This keeps the thread alive until its clock has been read.
   In test_thread_clocks the thread is joined, and on a loaded machine the
   busy thread's 0.2 s of work can take longer than the 0.4 s sleep. In
   test_clock_of_a_gone_thread the thread is detached and loses its clock
   when it ends. */
static void *sleep_a_while(void *argument)
{
	struct timespec moment = {0, 400 * 1000000L};
	(void)argument;
	nanosleep(&moment, NULL);
	pthread_mutex_lock(&g_clock_guard);
	while (!g_idle_read)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

/* Lets the sleeping thread end, now that its clock has been read. */
static void let_idle_thread_end(void)
{
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 1;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
}

/* Check the calling thread's processor time and use pthread_getcpuclockid
   for two other threads. Both this test and the graphics device create
   joinable threads and call pthread_detach after creation. The test gets
   the busy thread's clock ID after detaching it. The device gets each
   drawing thread's clock ID first. Both read the clocks later. */
static void test_thread_clocks(void)
{
	pthread_t busy, idle;
	clockid_t busy_clock = 0, idle_clock = 0;
	int made_busy, made_idle, have_busy, have_idle;
	double start, worked, slept, before, after, used, own;
	struct timespec rest = {0, 300 * 1000000L};
	start = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	worked = work_for(0.1);
	nanosleep(&rest, NULL);
	slept = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	TEST_CHECK("clock_gettime", "the calling thread's processor time grows while it works (0.1 s)",
		start >= 0 && worked - start >= 0.1);
	TEST_CHECK("clock_gettime", "and by little while it sleeps (0.3 s)", slept >= worked && slept - worked < 0.1);
	made_busy = pthread_create(&busy, NULL, work_then_wait, NULL) == 0;
	made_idle = pthread_create(&idle, NULL, sleep_a_while, NULL) == 0;
	TEST_CHECK("pthread_detach", "detaches a thread whose clock is read later", made_busy && pthread_detach(busy) == 0);
	have_busy = made_busy && pthread_getcpuclockid(busy, &busy_clock) == 0;
	have_idle = made_idle && pthread_getcpuclockid(idle, &idle_clock) == 0;
	TEST_CHECK("pthread_getcpuclockid", "a clock for a running thread, detached or not", have_busy && have_idle);
	TEST_CHECK("pthread_getcpuclockid", "each thread's its own, not the calling thread's clock",
		have_busy && have_idle && busy_clock != idle_clock && busy_clock != CLOCK_THREAD_CPUTIME_ID &&
		idle_clock != CLOCK_THREAD_CPUTIME_ID);
	before = have_idle ? clock_seconds(idle_clock) : -1.0;
	pthread_mutex_lock(&g_clock_guard);
	while (made_busy && g_clock_stage < BUSY_WORKED)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	own = g_clock_own;
	pthread_mutex_unlock(&g_clock_guard);
	used = have_busy ? clock_seconds(busy_clock) : -1.0;
	after = have_idle ? clock_seconds(idle_clock) : -1.0;
	printf("NOTE pthread_getcpuclockid: the busy thread's clock %.3f s (its own reading %.3f s), the sleeping "
		"thread's %.3f s to %.3f s\n", used, own, before, after);
	TEST_CHECK("clock_gettime", "a detached busy thread's clock, read from another: its work (0.2 s)",
		own >= 0.2 && used >= own);
	TEST_CHECK("clock_gettime", "a sleeping thread's clock grows by little", before >= 0 && after >= before &&
		after < 0.1);
	let_idle_thread_end();
	TEST_CHECK("pthread_join", "joins the thread whose clock was read", made_idle && pthread_join(idle, NULL) == 0);
	/* the busy thread let go; it ends on its own */
	pthread_mutex_lock(&g_clock_guard);
	g_clock_stage = made_busy ? BUSY_MAY_END : BUSY_ENDING;
	pthread_cond_broadcast(&g_clock_changed);
	while (g_clock_stage < BUSY_ENDING)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	pthread_mutex_unlock(&g_clock_guard);
}

/* Check that a detached thread's clock starts failing with EINVAL as the thread finishes.
   Try to reuse the memory of the thread's record and check that the read still fails with EINVAL. */
static void test_clock_of_a_gone_thread(void)
{
	pthread_t thread;
	clockid_t clock = 0;
	struct timespec now, moment = {0, 1000000L};
	enum { THREAD_RECORD_WORDS = 7 };
	int *blocks[200];
	int i, have, failed, word;
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 0;
	pthread_mutex_unlock(&g_clock_guard);
	have = pthread_create(&thread, NULL, sleep_a_while, NULL) == 0 && pthread_getcpuclockid(thread, &clock) == 0;
	have = have && pthread_detach(thread) == 0 && clock_gettime(clock, &now) == 0;
	let_idle_thread_end();
	errno = 0;
	for (i = 0, failed = 0; have && i < 20000 && !(failed = clock_gettime(clock, &now) != 0); i++)
		nanosleep(&moment, NULL);
	TEST_CHECK("clock_gettime", "a detached thread's clock fails (EINVAL) once the thread is gone",
		have && failed && errno == EINVAL);
	/* Try to reuse the detached thread's memory. On 32-bit Windows,
	   port_thread_record in host_windows_threads.c takes seven
	   4-byte words. The clock ID encodes the record's address.
	   Fill every word with -2, the Windows handle for the calling
	   thread. A clock that still reads the freed record could then
	   return the calling thread's time instead of failing. */
	for (i = 0; i < 200; i++)
	{
		blocks[i] = malloc(THREAD_RECORD_WORDS * sizeof(*blocks[i]));
		if (blocks[i])
			for (word = 0; word < THREAD_RECORD_WORDS; word++)
				blocks[i][word] = -2;
	}
	errno = 0;
	failed = clock_gettime(clock, &now) != 0;
	TEST_CHECK("clock_gettime", "and goes on failing when its memory is used again", have && failed && errno == EINVAL);
	for (i = 0; i < 200; i++)
		free(blocks[i]);
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 0; /* for the next thread that sleeps a while */
	pthread_mutex_unlock(&g_clock_guard);
}

/* ---- many threads at once ---- */

enum { ITEMS_EACH = 1500 };
static pthread_cond_t g_items_changed = PTHREAD_COND_INITIALIZER;
static int g_items, g_items_taken, g_items_late;
static pthread_once_t g_first_call = PTHREAD_ONCE_INIT;
static volatile int g_first_calls;
static int g_first_seen, g_threads_run;

/* the time so many seconds from now on the real-time clock */
static struct timespec seconds_from_now(int seconds)
{
	struct timespec when;
	clock_gettime(CLOCK_REALTIME, &when);
	when.tv_sec += seconds;
	return when;
}

/* Add one item at a time and signal once per item. Alternate between
   signaling before and after releasing the mutex. Every third item takes
   the mutex with a limit of 60 seconds, and a lock that fails counts in
   g_items_late. Half the threads add items here and half take them in
   take_items, whose 60-second limit on the wait for an item lets the
   test finish if a signal is lost. */
static void *put_items(void *argument)
{
	int i;
	for (i = 0; i < ITEMS_EACH; i++)
	{
		struct timespec limit = seconds_from_now(60);
		if (i % 3 == 0 ? pthread_mutex_timedlock(&g_guard, &limit) : pthread_mutex_lock(&g_guard))
		{
			__atomic_add_fetch(&g_items_late, 1, __ATOMIC_RELAXED);
			continue;
		}
		g_items++;
		if (i % 2)
			pthread_cond_signal(&g_items_changed);
		pthread_mutex_unlock(&g_guard);
		if (!(i % 2))
			pthread_cond_signal(&g_items_changed);
	}
	return argument;
}

static void *take_items(void *argument)
{
	int i;
	for (i = 0; i < ITEMS_EACH; i++)
	{
		struct timespec limit = seconds_from_now(60);
		int result = 0;
		pthread_mutex_lock(&g_guard);
		while (g_items == 0 && result == 0)
			result = pthread_cond_timedwait(&g_items_changed, &g_guard, &limit);
		if (g_items > 0)
		{
			g_items--;
			g_items_taken++;
		}
		else
			g_items_late++;
		pthread_mutex_unlock(&g_guard);
	}
	return argument;
}

/* Count how many times pthread_once runs this routine. Sleep first
   so other threads have time to call pthread_once while it runs. */
static void first_call(void)
{
	struct timespec moment = {0, 20 * 1000000L};
	nanosleep(&moment, NULL);
	g_first_calls++;
}

static void *call_first(void *argument)
{
	pthread_once(&g_first_call, first_call);
	if (g_first_calls == 1)
		__atomic_add_fetch(&g_first_seen, 1, __ATOMIC_RELAXED);
	return argument;
}

static void *run_and_end(void *argument)
{
	__atomic_add_fetch(&g_threads_run, 1, __ATOMIC_RELAXED);
	return argument;
}

static void test_items_of_eight_threads(void)
{
	const int started = run_threads(8, put_items, take_items);
	TEST_CHECK("pthread_cond_timedwait", "no signal is lost: four threads take what four put (6000 items)",
		started == 8 && g_items == 0 && g_items_taken == 4 * ITEMS_EACH && g_items_late == 0);
}

static void test_first_call_of_eight_threads(void)
{
	const int started = run_threads(8, call_first, call_first);
	TEST_CHECK("pthread_once", "of eight threads at once: one runs the routine, and all return after it",
		started == 8 && g_first_calls == 1 && g_first_seen == 8);
}

static void test_joined_and_detached_threads(void)
{
	static pthread_t threads[200];
	int i, joined = 0, detached = 0;
	for (i = 0; i < 200; i++)
	{
		void *result = NULL;
		if (pthread_create(&threads[i], NULL, run_and_end, &threads[i]) != 0)
			continue;
		if (i % 2)
			detached += pthread_detach(threads[i]) == 0;
		else
			joined += pthread_join(threads[i], &result) == 0 && result == (void *)&threads[i];
	}
	for (i = 0; i < 5000 && __atomic_load_n(&g_threads_run, __ATOMIC_RELAXED) < 200; i++)
	{
		struct timespec moment = {0, 1000000L};
		nanosleep(&moment, NULL);
	}
	TEST_CHECK("pthread_create", "200 threads one after another, every second one detached as it runs or ends",
		joined == 100 && detached == 100 && g_threads_run == 200);
}
