/* Check the Windows console writer with a simulated timer and thread on 64-bit Linux (x86).
   clang --target=x86_64-linux-gnu -O1 -fms-extensions -Wno-ignored-attributes -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/console_wait_test.c -o build/console_wait && build/console_wait */
#define _WIN32
#include "../host_windows.c"

static int elapsed, tick, finish, writes;
static void (*writer)(void *);
static void *line;

/* Complete the write on the selected tick, or after the caller has returned. */
static void advance(void)
{
	if (elapsed == finish)
		writer(line);
}

/* Keep the writer until its turn, which may come before the caller starts waiting. */
uintptr_t _beginthread(void (*routine)(void *), unsigned int size, void *data)
{
	writer = routine;
	line = data;
	advance();
	return 1;
}

/* A short sleep lasts one timer tick. */
unsigned long SleepEx(unsigned long ms, int alertable)
{
	elapsed += tick;
	advance();
	return 0;
}

/* Give the port's own monotonic clock the time since the write began. */
int port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	now->tv_sec = elapsed / 1000;
	now->tv_nsec = (elapsed % 1000) * 1000000;
	return 0;
}

/* Standard error has no valid handle. A console is available for a single character. */
intptr_t _get_osfhandle(int handle) { return -1; }
int GetConsoleMode(void *handle, unsigned long *mode) { return 0; }
int MultiByteToWideChar(unsigned cp, unsigned long flags, const char *s, int n, unsigned short *w, int size) { return 2; }
void *CreateFileW(const unsigned short *s, unsigned long a, unsigned long b, void *c, unsigned long d, unsigned long e,
	void *f) { return &writes; }
void *LoadLibraryA(const char *s) { return NULL; }
port_library_call GetProcAddress(void *h, const char *s) { return NULL; }
int WriteConsoleW(void *h, const unsigned short *s, unsigned long n, unsigned long *written, void *reserved)
{
	writes++;
	return 1;
}

/* With a constant timer interval the only live state is the tick count.
   At each tick the writer can finish or remain blocked. Finishing ends
   the path, and every later finish is equivalent once the caller leaves. */
int main(void)
{
	for (tick = 16; tick >= 1; tick--)
	{
		int deadline = (500 + tick - 1) / tick * tick;
		for (finish = 0; finish <= deadline + tick; finish += tick)
		{
			elapsed = writes = 0;
			port_host_console_say("x");
			if (elapsed != (finish < deadline ? finish : deadline) || writes != (finish <= deadline))
			{
				printf("FAIL console, %d ms ticks, finish at %d, waited %d ms\n", tick, finish, elapsed);
				return 1;
			}
			if (!writes)
				writer(line);
		}
	}
	printf("PASS console waits on 1 to 16 ms ticks\n");
	return 0;
}
