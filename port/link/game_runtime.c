/* port/link/game_runtime.c: the C runtime functions the game's own objects
   call on the paths a run with the game's data reaches, and that no game
   file defines, for the port's link.

   The console linked its C library into the game. port/compat declares the
   names the game uses (each a C call, __cdecl), and the port's compat
   runtime defines those whose host behaviour differs in a way the game
   relies on (rand, memcpy of overlapping blocks, fopen, qsort, the wide
   text calls, under port_ names). Every other C runtime name the game's
   objects call is left to the host's libraries. This file gives each of
   those the game is seen to call (port/link.py --count-calls, with the
   game's data: port/link/README.md, "The game's C runtime calls") a
   definition of its own, under the name port_game_<name>; port/link.py
   points the link's copies of the game's objects at it (the game's source
   and objects are unchanged), and the port's own code keeps calling the
   host's library by the plain name.

   Each one here is the host C library's function: the game's calls of each
   (their arguments and how the game uses the result) find the meaning the
   host's function has. The notes say what the game relies on, and
   port/link/link_test.py's runtime check calls each one as a game file
   does and checks it. A name whose host meaning differs would get a body
   of the port's own here, written from the game's usage; none of the
   names called so far needs one.

   The definitions also give the host's library the stack it is built for:
   the game's code keeps the stack 4-byte aligned, as Microsoft's ABI does,
   and the host's 32-bit library may assume 16 bytes (the port's runtime is
   built with -mstackrealign for the same reason). Each definition
   realigns the stack on entry and calls the host's function (a compiler
   barrier after the call keeps it a call, not a jump on the game's stack).

   Host code, built as port/link.py builds the port's C files (the host's
   own 32-bit ABI). An ELF host only: a Windows build links the game with
   a Microsoft C library, which has the console's meanings itself. */

#if defined(__ELF__)

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PORT_GAME __attribute__((force_align_arg_pointer, noinline, used))
#define PORT_GAME_CALLED() __asm__ __volatile__("" : : : "memory")

/* ---------------------------------------------------------------- memory

   memset and memcpy: the game's own calls, and the copies and clears its
   compiler makes by itself (an aggregate assigned or zeroed); such a copy
   never overlaps (port/compat/string.h). memmove: overlapping blocks (the
   game's lists shifted in place). memcmp: the game tests the result for
   zero only, directly or through its wrapper (src/cseries_memory.cpp, whose
   one caller tests the difference against zero). */

PORT_GAME void *port_game_memset(void *destination, int value, size_t count)
{
	void *result = memset(destination, value, count);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void *port_game_memcpy(void *destination, const void *source, size_t count)
{
	void *result = memcpy(destination, source, count);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void *port_game_memmove(void *destination, const void *source, size_t count)
{
	void *result = memmove(destination, source, count);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_memcmp(const void *a, const void *b, size_t count)
{
	int result = memcmp(a, b, count);
	PORT_GAME_CALLED();
	return result;
}

/* ------------------------------------------------------------------ text

   strcmp: tested for zero only at every call site. strlen, strncpy (the
   bound counts the zeros it pads with, and a text as long as the bound is
   left without one: the game's fixed fields), strrchr (the last path
   separator), strspn and strpbrk (the font list's and the text parser's
   tokens, between delimiters), strstr (the first place a text holds
   another, or null; the game tests it for null or reads from it): the C
   standard's meanings, which the console's library and the host's
   share. */

PORT_GAME int port_game_strcmp(const char *a, const char *b)
{
	int result = strcmp(a, b);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME size_t port_game_strlen(const char *text)
{
	size_t result = strlen(text);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_strncpy(char *destination, const char *source, size_t count)
{
	char *result = strncpy(destination, source, count);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_strrchr(const char *text, int character)
{
	char *result = strrchr(text, character);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME size_t port_game_strspn(const char *text, const char *accept)
{
	size_t result = strspn(text, accept);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_strpbrk(const char *text, const char *accept)
{
	char *result = strpbrk(text, accept);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_strstr(const char *text, const char *pattern)
{
	char *result = strstr(text, pattern);
	PORT_GAME_CALLED();
	return result;
}

/* ------------------------------------------------------------------ math

   The double functions of the C standard, each a C call returning its
   result on the x87 stack, as the game's objects call them (port/compat/
   math.h; the float forms there compute in these). The game calls each
   with the meaning the standard gives it: fmod's result takes the sign of
   its first argument, atan2 gives the angle in all four quadrants, floor
   and ceil round toward minus and plus infinity, acos of a value the game
   has clamped to [-1, 1] (src/clamped_arccosine.cpp). The last bits of a
   result are the host's (the console's library has its own algorithms;
   port/README.md, "Host differences"). */

#define PORT_GAME_MATH1(name) \
	PORT_GAME double port_game_##name(double x) \
	{ \
		double result = name(x); \
		PORT_GAME_CALLED(); \
		return result; \
	}
#define PORT_GAME_MATH2(name) \
	PORT_GAME double port_game_##name(double x, double y) \
	{ \
		double result = name(x, y); \
		PORT_GAME_CALLED(); \
		return result; \
	}

PORT_GAME_MATH1(sqrt)
PORT_GAME_MATH1(sin)
PORT_GAME_MATH1(cos)
PORT_GAME_MATH1(tan)
PORT_GAME_MATH1(acos)
PORT_GAME_MATH1(atan)
PORT_GAME_MATH1(exp)
PORT_GAME_MATH1(log)
PORT_GAME_MATH1(log10)
PORT_GAME_MATH1(floor)
PORT_GAME_MATH1(ceil)
PORT_GAME_MATH2(atan2)
PORT_GAME_MATH2(pow)
PORT_GAME_MATH2(fmod)

#undef PORT_GAME_MATH1
#undef PORT_GAME_MATH2

/* ------------------------------------------------------------ the system

   time: the calendar time in seconds since 1970 as a 32-bit long, stored
   through the pointer when it is not null; the game passes null and uses
   the result as a random seed and as the network session's time stamps.
   The console's time_t is a long (port/compat/time.h); the host's may be
   wider, so the value is taken as the host gives it and narrowed.

   atexit: the game's static objects register their destructors with it
   while the static constructors run, before main (clang's code for the
   Microsoft targets calls it; the console's compiler did the same through
   its library). The host's atexit keeps the order of registration, which
   port/link/start.cpp relies on to leave them unrun. */

PORT_GAME long port_game_time(long *now)
{
	time_t host = time(NULL);
	long result = (long)host;
	PORT_GAME_CALLED();
	if (now != NULL)
		*now = result;
	return result;
}

PORT_GAME int port_game_atexit(void (*function)(void))
{
	int result = atexit(function);
	PORT_GAME_CALLED();
	return result;
}

#else

/* a translation unit must declare something */
typedef int port_game_runtime_unused;

#endif /* __ELF__ */
