/* port/checks/host/command_clock.c: the host's clock under the name that the linker gives it in a test with a clock of its
   own. run.py --command links it into every program of a test.

   Such a test has the linker turn each call of clock_gettime into one of __wrap_clock_gettime. The port's files call the
   clock by its 64-bit name, so on a PC a test defines only that one's. The address checker's library calls the plain name,
   and the program would not link. A test that defines this function itself keeps its own: this one is weak. */

#define _GNU_SOURCE
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
__attribute__((weak)) int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	return (int)syscall(SYS_clock_gettime, clock, now);
}
