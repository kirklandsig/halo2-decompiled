/* port/speed/host/sampler.c: This profiler samples the game's threads to find
   where they spend processor time. run.py builds it for 32-bit Linux as a
   shared object and loads it into the game with LD_PRELOAD. Nothing in the
   port links to it.

   Start at speed_begin, which sets up sampling. speed_tick records a sample
   in the interrupted thread. speed_watch calls speed_drain to write samples
   to the file. pthread_create sets up sampling for new threads.

   Each sampled thread has a timer that counts its own processor time.
   At each tick the interrupted thread records its ID, the time and the
   instruction address in a ring in memory. Its samples show where it spends
   processor time. A separate thread writes samples from the ring to a file
   and sleeps for 20 ms between passes. If the run stops abruptly, samples
   still in the ring can be lost.

   The settings:
     HALO2_SPEED_SAMPLES      the file; without it the sampler does nothing
     HALO2_SPEED_INTERVAL_US  a thread's processor time between two samples, in
                              microseconds (2000)
     HALO2_SPEED_EXE          the one program sampled, by its file's name
                              (image-run.elf, the run image of port/link.py)

   Every two seconds it also writes two files beside the samples: FILE.maps,
   which program or library each code address belongs to, so that run.py can
   name the code, and FILE.threads, every thread's name and processor time.

   Why a timer for each thread: with one timer for the whole process, a tick
   that falls to a thread which blocks the signal would go to another thread,
   which may be asleep. Its signal could also come after the port has started
   its program again (port/runtime/places_linux.c) and end the new program.
   The system takes the threads' timers away at that start.

   Why the ring is small: the game's memory has fixed places high in the
   address space, and a large block of the sampler's could lie in one. */

#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

/* the file: a header of 16 words, then the samples, 4 words each
   (port/speed/measure/run_files.py reads it) */
#define SPEED_MAGIC 0x31505053u /* "SPP1" */
#define SPEED_RING 65536u       /* samples, 1 MB of them; a power of two */
enum speed_header_word {
	SPEED_HEADER_MAGIC,
	SPEED_HEADER_INTERVAL,  /* microseconds */
	SPEED_HEADER_TAKEN,     /* the ticks so far */
	SPEED_HEADER_DROPPED,   /* of them, those the ring had no room for */
	SPEED_HEADER_RING,
	SPEED_HEADER_PROCESS,   /* the process, which is its main thread's id too */
	SPEED_HEADER_SECONDS,   /* the time of day at the start */
	SPEED_HEADER_THOUSANDTHS,
	SPEED_HEADER_WORDS = 16
};
#define SPEED_MIN_INTERVAL_US 100
#define SPEED_DRAIN_NS 20000000 /* between two looks at the ring */
#define SPEED_LOOK_ROUNDS 100   /* the maps and the threads are written at every 100th: 2 s */

struct speed_sample {
	uint32_t milliseconds; /* since the sampler started */
	uint32_t thread;       /* the host's thread id */
	uint32_t address;      /* the interrupted instruction */
	uint32_t sequence;     /* the sample's number plus one, once it is whole; 0 in the file */
};

static struct speed_sample speed_ring[SPEED_RING];
static uint32_t speed_taken;     /* ticks that asked for a slot */
static uint32_t speed_dropped;   /* of them, those the ring had no room for */
static uint32_t speed_slots_done;  /* slots the writer is done with */
static struct timespec speed_start;
static char speed_path[4096];
static int speed_file = -1;
static uint32_t speed_header[SPEED_HEADER_WORDS];
static long speed_interval_us;
static int speed_on;

static uint32_t speed_now_ms(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint32_t)((now.tv_sec - speed_start.tv_sec) * 1000 + (now.tv_nsec - speed_start.tv_nsec) / 1000000);
}

/* Record a sample in the interrupted thread. Each tick claims a number
   even if the ring is full and the sample is lost. Write the sequence
   number last so the writer knows the sample is complete. */
static void speed_tick(int signal_number, siginfo_t *info, void *context)
{
	ucontext_t *u = (ucontext_t *)context;
	uint32_t slot;
	struct speed_sample *s;
	(void)signal_number;
	(void)info;
	slot = __atomic_fetch_add(&speed_taken, 1u, __ATOMIC_RELAXED);
	if (slot - __atomic_load_n(&speed_slots_done, __ATOMIC_ACQUIRE) >= SPEED_RING) {
		__atomic_fetch_add(&speed_dropped, 1u, __ATOMIC_RELEASE);
		return;
	}
	s = &speed_ring[slot & (SPEED_RING - 1)];
	s->milliseconds = speed_now_ms();
	s->thread = (uint32_t)syscall(SYS_gettid);
#if defined(__i386__)
	s->address = (uint32_t)u->uc_mcontext.gregs[REG_EIP];
#else
	s->address = 0;
	(void)u;
#endif
	__atomic_store_n(&s->sequence, slot + 1, __ATOMIC_RELEASE);
}

/* Write complete samples to the file in order. An unfinished slot holds
   up the rest. Its tick is still in progress or the sample was dropped
   and the slot stays empty. Skip it once the number of ticks, starting
   with that slot, reaches half the ring's capacity.
   Only one caller may run this function at a time. speed_drain ensures this. */
static void speed_drain_alone(void)
{
	/* Each tick claims a number before reporting a drop. Read in reverse order
	   so every drop in this header belongs to a tick it counts. */
	uint32_t dropped = __atomic_load_n(&speed_dropped, __ATOMIC_ACQUIRE);
	uint32_t taken = __atomic_load_n(&speed_taken, __ATOMIC_ACQUIRE);
	struct speed_sample out[1024];
	unsigned n = 0;
	while (speed_slots_done != taken) {
		struct speed_sample *s = &speed_ring[speed_slots_done & (SPEED_RING - 1)];
		if (__atomic_load_n(&s->sequence, __ATOMIC_ACQUIRE) != speed_slots_done + 1) {
			if (taken - speed_slots_done < SPEED_RING / 2)
				break;
		} else {
			out[n] = *s;
			out[n].sequence = 0;
			if (++n == sizeof out / sizeof out[0]) {
				if (write(speed_file, out, sizeof out) < 0)
					return;
				n = 0;
			}
		}
		__atomic_store_n(&speed_slots_done, speed_slots_done + 1, __ATOMIC_RELEASE);
	}
	if (n && write(speed_file, out, n * sizeof out[0]) < 0)
		return;
	speed_header[SPEED_HEADER_TAKEN] = taken;
	speed_header[SPEED_HEADER_DROPPED] = dropped;
	if (pwrite(speed_file, speed_header, sizeof speed_header, 0) < 0)
		return;
}

static int speed_draining;

/* Try to write the available samples from the ring. The writer thread
   and the thread that ends the run must take turns. */
static void speed_drain(void)
{
	unsigned tries = 0;
	/* (at most about a second: the writer's thread may have stopped inside
	   speed_drain_alone when the process is ending) */
	while (__atomic_exchange_n(&speed_draining, 1, __ATOMIC_ACQUIRE)) {
		struct timespec wait = {0, 1000000};
		if (++tries > 1000)
			return;
		nanosleep(&wait, NULL);
	}
	speed_drain_alone();
	__atomic_store_n(&speed_draining, 0, __ATOMIC_RELEASE);
}

/* the lines of the process's map that hold code, into FILE.maps. They go
   through a temporary name, so a reader never sees half a file, and one the
   disk had no room for leaves the last whole one in its place */
static void speed_copy_maps(void)
{
	char out[4200], tmp[4300], line[4608];
	FILE *in, *f;
	int whole;
	snprintf(out, sizeof out, "%s.maps", speed_path);
	snprintf(tmp, sizeof tmp, "%s.tmp", out);
	in = fopen("/proc/self/maps", "r");
	if (!in)
		return;
	f = fopen(tmp, "w");
	if (f) {
		while (fgets(line, sizeof line, in)) {
			char *perms = strchr(line, ' ');
			if (perms && strlen(perms) > 4 && perms[3] == 'x')
				fputs(line, f);
		}
		whole = !ferror(in) && !ferror(f);
		if (fclose(f) == 0 && whole)
			rename(tmp, out);
		else
			unlink(tmp);
	}
	fclose(in);
}

/* Appends each thread's name, processor time and wait for a processor to ROWS.
   Each row gives milliseconds, thread id, user ticks, system ticks, name and
   milliseconds spent ready to run (-1 if the scheduler's count cannot be read). */
static void speed_threads(FILE *rows)
{
	DIR *dir = opendir("/proc/self/task");
	struct dirent *entry;
	uint32_t now = speed_now_ms();
	if (!dir)
		return;
	while ((entry = readdir(dir)) != NULL) {
		char path[256], text[1024], name[64];
		unsigned long user = 0, system = 0;
		long long waited;
		char *open_paren, *close_paren;
		FILE *f;
		size_t n, i;
		if (entry->d_name[0] == '.')
			continue;
		snprintf(path, sizeof path, "/proc/self/task/%s/stat", entry->d_name);
		f = fopen(path, "r");
		if (!f)
			continue;
		n = fread(text, 1, sizeof text - 1, f);
		fclose(f);
		text[n] = 0;
		open_paren = strchr(text, '(');
		close_paren = strrchr(text, ')');
		if (!open_paren || !close_paren || close_paren < open_paren)
			continue;
		n = (size_t)(close_paren - open_paren - 1);
		if (n >= sizeof name)
			n = sizeof name - 1;
		memcpy(name, open_paren + 1, n);
		name[n] = 0;
		for (i = 0; i < n; i++)
			if (name[i] == '\t' || name[i] == '\n')
				name[i] = ' ';
		/* after the name: state, then 10 numbers, then utime and stime */
		if (sscanf(close_paren + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &system) != 2)
			continue;
		/* the second of the scheduler's three counts, in nanoseconds */
		waited = -1;
		snprintf(path, sizeof path, "/proc/self/task/%s/schedstat", entry->d_name);
		f = fopen(path, "r");
		if (f) {
			unsigned long long ran, delay;
			if (fscanf(f, "%llu %llu", &ran, &delay) == 2)
				waited = (long long)(delay / 1000000ull);
			fclose(f);
		}
		fprintf(rows, "%u\t%s\t%lu\t%lu\t%s\t%lld\n", now, entry->d_name, user, system, name, waited);
	}
	closedir(dir);
	fflush(rows);
}

/* Write samples from the ring to the file and sleep for 20 ms between
   passes. On the first pass and every 100 passes after that, update
   FILE.maps and append the thread counts to FILE.threads. */
static void *speed_watch(void *argument)
{
	char path[4200];
	FILE *rows;
	unsigned round = 0;
	(void)argument;
	snprintf(path, sizeof path, "%s.threads", speed_path);
	rows = fopen(path, "w");
	if (rows) {
		fprintf(rows, "milliseconds\tthread\tuser ticks\tsystem ticks\tname\twaited ms\n");
		fflush(rows);
	}
	for (;; round++) {
		struct timespec wait = {0, SPEED_DRAIN_NS};
		speed_drain();
		if (round % SPEED_LOOK_ROUNDS == 0) {
			speed_copy_maps();
			if (rows)
				speed_threads(rows);
		}
		while (nanosleep(&wait, &wait) != 0)
			;
	}
	return NULL;
}

/* a timer on the calling thread's own processor time, unless the thread
   blocks the signal */
static void speed_thread_timer(void)
{
	struct sigevent event;
	struct itimerspec every;
	sigset_t mask;
	timer_t timer;
	if (!speed_on || pthread_sigmask(SIG_SETMASK, NULL, &mask) != 0 || sigismember(&mask, SIGPROF))
		return;
	memset(&event, 0, sizeof event);
	event.sigev_notify = SIGEV_THREAD_ID;
	event.sigev_signo = SIGPROF;
	event._sigev_un._tid = (pid_t)syscall(SYS_gettid); /* the thread to signal */
	if (timer_create(CLOCK_THREAD_CPUTIME_ID, &event, &timer) != 0)
		return;
	every.it_interval.tv_sec = speed_interval_us / 1000000;
	every.it_interval.tv_nsec = (speed_interval_us % 1000000) * 1000;
	every.it_value = every.it_interval;
	timer_settime(timer, 0, &every, NULL);
}

struct speed_start_of {
	void *(*start)(void *);
	void *argument;
};

/* Set up the new thread's sampling timer before calling its function.
   Copy the start information from ARGUMENT and free ARGUMENT first. */
static void *speed_thread_start(void *argument)
{
	struct speed_start_of of = *(struct speed_start_of *)argument;
	sigset_t profile;
	free(argument);
	/* the host Vulkan device's threads start with every signal blocked.
	   They take the sampler's all the same: its handler is the sampler's
	   own and touches nothing of the thread's */
	sigemptyset(&profile);
	sigaddset(&profile, SIGPROF);
	if (speed_on)
		pthread_sigmask(SIG_UNBLOCK, &profile, NULL);
	speed_thread_timer();
	return of.start(of.argument);
}

/* in front of the host's thread creation: the new thread starts with its timer */
int pthread_create(pthread_t *thread, pthread_attr_t const *attributes, void *(*start)(void *), void *argument)
{
	static int (*real)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *);
	struct speed_start_of *of;
	int result;
	if (!real)
		real = (int (*)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *))dlsym(RTLD_NEXT,
			"pthread_create");
	if (!real)
		return EAGAIN;
	if (!speed_on || !(of = (struct speed_start_of *)malloc(sizeof *of)))
		return real(thread, attributes, start, argument);
	of->start = start;
	of->argument = argument;
	result = real(thread, attributes, speed_thread_start, of);
	if (result != 0)
		free(of);
	return result;
}

/* the last samples of a program that returns from main or calls exit */
__attribute__((destructor)) static void speed_end(void)
{
	if (speed_on)
		speed_drain();
}

/* Tries to write the last samples if sampling is on and ends the process with the game's exit status.
   On a normal exit the game calls _exit from an exit-time function (port/link/start.cpp) before
   any destructor or exit-time function the constructor below could register.
   If a signal asks the game to exit, the game can end by that signal before it calls _exit. */
void _exit(int status)
{
	if (speed_on)
		speed_drain();
	for (;;)
		syscall(SYS_exit_group, status);
}

__attribute__((constructor)) static void speed_begin(void)
{
	char const *path = getenv("HALO2_SPEED_SAMPLES");
	char const *interval_text = getenv("HALO2_SPEED_INTERVAL_US");
	char const *exe = getenv("HALO2_SPEED_EXE");
	long interval = interval_text ? strtol(interval_text, NULL, 10) : 2000;
	struct sigaction action;
	pthread_t watcher;
	sigset_t all, old;
	char self[4096];
	ssize_t self_length;

	if (!path || !*path || strlen(path) >= sizeof speed_path - 16)
		return;
	/* only the run's image (HALO2_SPEED_EXE, by its file name): not the
	   compilers or checks a run's build may start with the same settings */
	self_length = readlink("/proc/self/exe", self, sizeof self - 1);
	if (self_length <= 0)
		return;
	self[self_length] = 0;
	{
		char const *base = strrchr(self, '/');
		base = base ? base + 1 : self;
		if (strcmp(base, exe && *exe ? exe : "image-run.elf") != 0)
			return;
	}
	if (interval < SPEED_MIN_INTERVAL_US)
		interval = SPEED_MIN_INTERVAL_US;
	strcpy(speed_path, path);
	speed_file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (speed_file < 0)
		return;
	clock_gettime(CLOCK_MONOTONIC, &speed_start);
	speed_header[SPEED_HEADER_MAGIC] = SPEED_MAGIC;
	speed_header[SPEED_HEADER_INTERVAL] = (uint32_t)interval;
	speed_header[SPEED_HEADER_RING] = SPEED_RING;
	speed_header[SPEED_HEADER_PROCESS] = (uint32_t)getpid();
	{
		struct timespec wall;
		clock_gettime(CLOCK_REALTIME, &wall);
		speed_header[SPEED_HEADER_SECONDS] = (uint32_t)wall.tv_sec;
		speed_header[SPEED_HEADER_THOUSANDTHS] = (uint32_t)(wall.tv_nsec / 1000000);
	}
	if (write(speed_file, speed_header, sizeof speed_header) != (ssize_t)sizeof speed_header) {
		close(speed_file);
		speed_file = -1;
		return;
	}

	/* the writer starts with every signal blocked, so it takes none of the
	   game's. It gets no timer, as speed_on is not set yet */
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &old);
	if (pthread_create(&watcher, NULL, speed_watch, NULL) != 0) {
		pthread_sigmask(SIG_SETMASK, &old, NULL);
		return;
	}
	pthread_sigmask(SIG_SETMASK, &old, NULL);

	memset(&action, 0, sizeof action);
	action.sa_sigaction = speed_tick;
	action.sa_flags = SA_SIGINFO | SA_RESTART;
	sigemptyset(&action.sa_mask);
	sigaction(SIGPROF, &action, NULL);
	speed_interval_us = interval;
	speed_on = 1;
	speed_thread_timer();   /* the main thread's */
}
