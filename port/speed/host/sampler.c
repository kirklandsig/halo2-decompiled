/* port/speed/host/sampler.c: a sampling profiler for a run of the port,
   loaded into the run's image from outside (LD_PRELOAD) by
   port/speed/run.py; nothing of it is linked into the port. It lives one
   folder below port/speed so port/link.py, which links every C file one
   level under port/, never picks it up.

   With HALO2_SPEED_SAMPLES naming a file, and in a program whose file
   name is HALO2_SPEED_EXE (image-run.elf, link.py's run image, by
   default), it gives every thread a timer on the thread's own processor
   time (every HALO2_SPEED_INTERVAL_US microseconds of it, 2000 by
   default; the main thread at the start, every other one as it starts,
   through a wrapper around the host's thread creation). At each tick it
   puts the interrupted thread's id, the time
   since the start and the address it was running at into a small ring
   (1 MB), and a thread of its own writes the ring out to the file every
   20 ms: at most that much is lost however the run ends. Each tick goes
   to the thread whose time ran out, so the samples split each thread's
   processor time by code address. The host Vulkan device's own threads
   start with every signal blocked: the wrapper unblocks the sampler's
   signal in each new thread first. A process-wide timer would hand a
   blocking thread's ticks to some other thread asleep in a system call,
   and its end-of-time signal would also outlive the port's own
   restart of its program (port/graphics/graphics_memory.c runs itself
   again when the host's libraries took its memory window), which the
   per-thread timers do not: the host deletes them at that restart.

   The same thread copies the code lines of the process's map of loaded
   files (so run.py can name the code of the shared libraries, the host's
   Vulkan device among them) and every thread's name and processor time
   to two files beside the samples, every two seconds.

   The ring is small on purpose: the graphics device maps its memory at a
   fixed window high in the address space (port/graphics/graphics_memory.c)
   and a large mapping of the sampler's could take it.

   Plain C99 with the host's calls only; built by run.py for the 32-bit
   Linux host as a shared object. */

#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

/* the file: a header of 16 words, then the samples, 4 words each */
#define SPEED_MAGIC 0x31505053u /* "SPP1" */
#define SPEED_HEADER_WORDS 16
#define SPEED_RING 65536u       /* samples; a power of two */

struct speed_sample {
	uint32_t milliseconds; /* since the sampler started */
	uint32_t thread;       /* the host's thread id */
	uint32_t address;      /* the interrupted instruction */
	uint32_t sequence;     /* the sample's number plus one, once it is whole */
};

static struct speed_sample speed_ring[SPEED_RING];
static uint32_t speed_taken;     /* samples asked for a slot */
static uint32_t speed_dropped;   /* samples the writer had not made room for */
static uint32_t speed_written;   /* samples written to the file */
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

static void speed_tick(int signal_number, siginfo_t *info, void *context)
{
	ucontext_t *u = (ucontext_t *)context;
	uint32_t slot;
	struct speed_sample *s;
	(void)signal_number;
	(void)info;
	slot = __atomic_fetch_add(&speed_taken, 1u, __ATOMIC_RELAXED);
	if (slot - __atomic_load_n(&speed_written, __ATOMIC_ACQUIRE) >= SPEED_RING) {
		__atomic_fetch_add(&speed_dropped, 1u, __ATOMIC_RELAXED);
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

/* the samples that are whole, in order, to the file; a dropped sample's
   slot is skipped once the ones after it are whole. The writer's thread and
   the end of the run (speed_end, _exit below) each come through speed_drain,
   one at a time */
static void speed_drain_alone(void)
{
	uint32_t taken = __atomic_load_n(&speed_taken, __ATOMIC_ACQUIRE);
	struct speed_sample out[1024];
	unsigned n = 0;
	while (speed_written != taken) {
		struct speed_sample *s = &speed_ring[speed_written & (SPEED_RING - 1)];
		if (__atomic_load_n(&s->sequence, __ATOMIC_ACQUIRE) != speed_written + 1) {
			/* not whole yet (a tick in progress), or never written (a
			   dropped one): wait for the next round unless it is old */
			if (taken - speed_written < SPEED_RING / 2)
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
		__atomic_store_n(&speed_written, speed_written + 1, __ATOMIC_RELEASE);
	}
	if (n && write(speed_file, out, n * sizeof out[0]) < 0)
		return;
	speed_header[2] = taken;
	speed_header[3] = __atomic_load_n(&speed_dropped, __ATOMIC_RELAXED);
	if (pwrite(speed_file, speed_header, sizeof speed_header, 0) < 0)
		return;
}

static int speed_draining;

static void speed_drain(void)
{
	unsigned tries = 0;
	/* (at most about a second: the writer's thread may have stopped inside
	   it when the process is ending) */
	while (__atomic_exchange_n(&speed_draining, 1, __ATOMIC_ACQUIRE)) {
		struct timespec wait = {0, 1000000};
		if (++tries > 1000)
			return;
		nanosleep(&wait, NULL);
	}
	speed_drain_alone();
	__atomic_store_n(&speed_draining, 0, __ATOMIC_RELEASE);
}

/* the executable lines of the process's map of loaded files (code
   only: which file each code address belongs to), into PATH.maps through
   a temporary name, so a reader never sees half a file */
static void speed_copy_maps(void)
{
	char out[4200], tmp[4300], line[4608];
	FILE *in, *f;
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
		fclose(f);
		rename(tmp, out);
	}
	fclose(in);
}

/* every thread's name and processor time, appended as rows:
   milliseconds, thread id, user ticks, system ticks, name, and (round 249)
   the milliseconds the thread has waited, ready to run, for a processor
   (the host's scheduler counts; -1 where the host keeps none) */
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
		/* round 249: the second of the scheduler's three counts, in
		   nanoseconds */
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
		struct timespec wait = {0, 20000000};
		speed_drain();
		if (round % 100 == 0) {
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

static void *speed_thread_start(void *argument)
{
	struct speed_start_of of = *(struct speed_start_of *)argument;
	sigset_t profile;
	free(argument);
	/* a thread started with every signal blocked (the host Vulkan
	   device's) takes the sampler's tick all the same: its handler is the
	   sampler's own and touches nothing of the thread's */
	sigemptyset(&profile);
	sigaddset(&profile, SIGPROF);
	if (speed_on)
		pthread_sigmask(SIG_UNBLOCK, &profile, NULL);
	speed_thread_timer();
	return of.start(of.argument);
}

/* the host's thread creation, with the new thread's timer started first */
int pthread_create(pthread_t *thread, pthread_attr_t const *attributes, void *(*start)(void *), void *argument)
{
	static int (*real)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *);
	struct speed_start_of *of;
	int result;
	if (!real)
		real = (int (*)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *))dlsym(RTLD_NEXT,
			"pthread_create");
	if (!real)
		return 11; /* EAGAIN */
	if (!speed_on || !(of = (struct speed_start_of *)malloc(sizeof *of)))
		return real(thread, attributes, start, argument);
	of->start = start;
	of->argument = argument;
	result = real(thread, attributes, speed_thread_start, of);
	if (result != 0)
		free(of);
	return result;
}

/* a run that ends by returning from main or calling exit: the last
   samples too */
__attribute__((destructor)) static void speed_end(void)
{
	if (speed_on)
		speed_drain();
}

/* round 260: the whole game never gets there. Its main gives exit a function
   that ends the process at once with _exit (port/link/start.cpp), before any
   destructor and before every exit-time function given earlier; this file's
   constructor runs before main, so one of its own would be among those. So
   the image's call of _exit comes here first: the last samples are written,
   then the process ends with its status */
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
	if (interval < 100)
		interval = 100;
	strcpy(speed_path, path);
	speed_file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (speed_file < 0)
		return;
	clock_gettime(CLOCK_MONOTONIC, &speed_start);
	speed_header[0] = SPEED_MAGIC;
	speed_header[1] = (uint32_t)interval;
	speed_header[4] = SPEED_RING;
	speed_header[5] = (uint32_t)getpid();
	{
		struct timespec wall;
		clock_gettime(CLOCK_REALTIME, &wall);
		speed_header[6] = (uint32_t)wall.tv_sec;
		speed_header[7] = (uint32_t)(wall.tv_nsec / 1000000);
	}
	if (write(speed_file, speed_header, sizeof speed_header) != (ssize_t)sizeof speed_header) {
		close(speed_file);
		speed_file = -1;
		return;
	}

	/* the writer starts with every signal blocked (and so with no timer
	   of its own) */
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
