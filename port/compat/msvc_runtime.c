/* Host definitions for the Microsoft C and C++ calls the game needs.
   The private headers keep each subject together. Build them as one
   object with the host ABI, ahead of the host C library on Windows. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_settings.h"

typedef unsigned short port_wchar;

#if defined(__i386__) || defined(__x86_64__)
#define PORT_SPIN_PAUSE() __asm__ __volatile__("pause")
#else
#define PORT_SPIN_PAUSE() __asm__ __volatile__("yield")
#endif

/* Take the lock, waiting while another thread holds it.
   The waiting reads can be relaxed because only the successful
   exchange needs to acquire the protected data. */
static inline void port_spin_lock(volatile int *lock)
{
	while (__sync_lock_test_and_set(lock, 1))
		while (__atomic_load_n(lock, __ATOMIC_RELAXED))
			PORT_SPIN_PAUSE();
}

#include "runtime/control_word.h"
#include "runtime/text.h"
#include "runtime/sort.h"
#include "runtime/print.h"

/* The host supplies these calls directly on Windows. */
#if defined(__ELF__)

/* Microsoft's rand starts each thread at 1 and returns bits 16 to 30. */
static __thread unsigned int port_rand_state = 1;

int port_rand(void)
{
	port_rand_state = port_rand_state * 214013u + 2531011u;
	return (int)((port_rand_state >> 16) & 0x7fff);
}

/* Copy bytes even when the source and destination overlap.
   The virtual keyboard moves text both ways within one buffer.
   string.h handles constant-size copies separately. */
void *port_memcpy(void *destination, const void *source, size_t count)
{
	return memmove(destination, source, count);
}
#endif

/* Writes the host's path for a console path to host_path. Returns 0, or -1
   if it fails. It is in port/runtime/paths.c. If the program supplies no
   definition of port_host_path, callers can pass host paths directly. */
extern int port_host_path(const char *console_path, char *host_path, size_t size)
	__attribute__((weak));
#ifndef __ELF__
/* The Windows runtime handles long paths through its wide file calls. */
extern FILE *port_host_fopen(const char *path, const char *mode) __attribute__((weak));

static FILE *port_open_file(const char *name, const char *mode)
{
	return port_host_fopen ? port_host_fopen(name, mode) : fopen(name, mode);
}
#elif defined(__aarch64__) && !defined(__APPLE__) && !defined(PORT_APP)
static FILE *port_open_file(const char *name, const char *mode)
{
	/* The standalone ARM64 game stores the FILE pointer in four bytes.
	   Reject pointers that would lose their high bits. The app and the Mac
	   use four-byte handles instead. */
	FILE *file = fopen(name, mode);
	if ((__UINTPTR_TYPE__)file > 0xffffffffu)
	{
		fclose(file);
		return NULL;
	}
	return file;
}
#else
static FILE *port_open_file(const char *name, const char *mode)
{
	return fopen(name, mode);
}
#endif

FILE *port_fopen(const char *name, const char *mode)
{
	char host_path[4096];
	if (port_host_path) {
		if (port_host_path(name, host_path, sizeof(host_path)) != 0)
			return NULL;
		name = host_path;
	}
	return port_open_file(name, mode);
}

#ifdef __aarch64__
/* Seek from the given origin using the game's 32-bit offset.
   Convert it to the host's long so negative offsets keep their sign. */
int port_fseek(FILE *file, int offset, int origin)
{
	return fseek(file, offset, origin);
}
#endif

/* On ELF supply the stack probe and division helpers that Windows
   gets from its C library. _chkstk takes the frame size in EAX and
   touches each page before moving ESP. Preserve ECX and EDX because
   they may still hold arguments. */
#if defined(__i386__) && defined(__ELF__)
__asm__(
	".text\n"
	".globl _chkstk\n"
	".type _chkstk, @function\n"
	"_chkstk:\n"
	"\tpushl %ecx\n"
	"\tleal 8(%esp), %ecx\n"      /* the caller's ESP before the call */
	"\tsubl %eax, %ecx\n"         /* the new ESP */
	"\tmovl %esp, %eax\n"
	"1:\tsubl $0x1000, %eax\n"    /* each page above the new ESP */
	"\tcmpl %ecx, %eax\n"
	"\tjb 2f\n"
	"\ttestl %eax, (%eax)\n"
	"\tjmp 1b\n"
	"2:\ttestl %eax, (%ecx)\n"    /* and the new ESP's own */
	"\tmovl %esp, %eax\n"
	"\tmovl %ecx, %esp\n"
	"\tmovl (%eax), %ecx\n"       /* ECX back */
	"\tpushl 4(%eax)\n"           /* the return address */
	"\tret\n"
	".size _chkstk, . - _chkstk\n");
#endif

/* Read each argument separately. The game aligns the stack to four
   bytes. Realigning this frame leaves the arguments where they were,
   so a single aligned 16-byte load of the pair can fault. */
#define PORT_DIVISION_READ(type, name) type volatile name##_read = name
#if defined(__i386__) && defined(__ELF__)
long long __attribute__((stdcall)) port_alldiv(long long dividend, long long divisor)
	__asm__("_alldiv");
unsigned long long __attribute__((stdcall)) port_aulldiv(unsigned long long dividend,
                                                         unsigned long long divisor)
	__asm__("_aulldiv");
long long __attribute__((stdcall)) port_allrem(long long dividend, long long divisor)
	__asm__("_allrem");
unsigned long long __attribute__((stdcall)) port_aullrem(unsigned long long dividend,
                                                         unsigned long long divisor)
	__asm__("_aullrem");

long long __attribute__((stdcall)) port_alldiv(long long dividend, long long divisor)
{
	PORT_DIVISION_READ(long long, dividend);
	PORT_DIVISION_READ(long long, divisor);
	/* Negate in unsigned arithmetic so the least signed value wraps. */
	if (divisor_read == -1)
		return (long long)(0ULL - dividend_read);
	return dividend_read / divisor_read;
}

unsigned long long __attribute__((stdcall)) port_aulldiv(unsigned long long dividend,
                                                         unsigned long long divisor)
{
	PORT_DIVISION_READ(unsigned long long, dividend);
	PORT_DIVISION_READ(unsigned long long, divisor);
	return dividend_read / divisor_read;
}

long long __attribute__((stdcall)) port_allrem(long long dividend, long long divisor)
{
	PORT_DIVISION_READ(long long, dividend);
	PORT_DIVISION_READ(long long, divisor);
	/* Signed remainder also needs a representable quotient. */
	if (divisor_read == -1)
		return 0;
	return dividend_read % divisor_read;
}

unsigned long long __attribute__((stdcall)) port_aullrem(unsigned long long dividend,
                                                         unsigned long long divisor)
{
	PORT_DIVISION_READ(unsigned long long, dividend);
	PORT_DIVISION_READ(unsigned long long, divisor);
	return dividend_read % divisor_read;
}
#endif

#if defined(__ELF__)
static void port_tell(const char *message)
{
	fputs(message, stderr);
	fflush(stderr);
}
#else
/* Windows C libraries spell stderr differently. Both accept handle 2. */
int _write(int handle, const void *data, unsigned int count);
static void port_tell(const char *message) { _write(2, message, (unsigned int)strlen(message)); }
#endif

static void port_stop(const char *message)
{
	port_tell(message);
	abort();
}

#include "runtime/reciprocal_blocks.h"
#include "runtime/checks.h"

/* Compute 2 raised to the given power for older Windows libraries
   that lack exp2. Read the base at run time to keep clang from
   turning this pow back into exp2. */
#if !defined(__ELF__)
double pow(double base, double power);
double exp2(double power);

double exp2(double power)
{
	volatile double two = 2.0;
	return pow(two, power);
}
#endif

/* A call through a pure virtual slot cannot return. */
int _purecall(void)
{
	port_stop("pure virtual function called\n");
	return 0;
}

#include "runtime/operators.h"
