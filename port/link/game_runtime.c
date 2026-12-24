/* port/link/game_runtime.c: the C runtime functions the game's own objects
   call and no game file defines, for the port's link: the 27 a run with
   the game's data reaches, the 18 no run has reached yet (the file,
   print and scan calls, asin, atoi, calloc, free, strchr, strcpy,
   strncmp), and exp2, which clang writes for pow(2.0, x) where nothing keeps
   it from that (port/probe.py's flag does, for both systems); and,
   in a link whose game objects carry the host's names (GCC, clang's linux
   target), the 11 such a link's objects call besides (the last part).

   The console linked its C library into the game. port/compat declares the
   names the game uses (each a C call, __cdecl), and the port's compat
   runtime defines those whose host behaviour differs in a way the game
   relies on (rand, memcpy of overlapping blocks, fopen, qsort, the wide
   text calls, under port_ names). Every other C runtime name the game's
   objects call is left to the host's libraries. This file gives each of
   those (port/link/README.md, "The game's C runtime calls"; port/link.py
   --count-calls says which a run reaches) a definition of its own, under
   the name port_game_<name>; port/link.py
   points the link's copies of the game's objects at it (the game's source
   and objects are unchanged), and the port's own code keeps calling the
   host's library by the plain name.

   Each one here is the host C library's function: the game's calls of each
   (their arguments and how the game uses the result) find the meaning the
   host's function has. The notes say what the game relies on, and
   port/link/link_test.py's runtime check calls each one as a game file
   does and checks it (those no run reaches against the host's own
   function too, edge cases included). A name whose host meaning differs
   would get a body of the port's own here, written from the game's usage;
   none of the 46 needs one.

   The definitions also give the host's library the stack it is built for:
   the game's code keeps the stack 4-byte aligned, as Microsoft's ABI does,
   and the host's 32-bit library may assume 16 bytes (the port's runtime is
   built with -mstackrealign for the same reason). Each definition
   realigns the stack on entry and calls the host's function (a compiler
   barrier after the call keeps it a call, not a jump on the game's stack).

   The arguments stay where the game put them, on its 4-byte-aligned stack,
   and the compiler does not know that: in a function that realigns its
   frame, clang still takes the incoming arguments for 16-byte aligned, and
   when they make 16 bytes or more (two doubles, two 64-bit integers, four
   4-byte arguments) it hands them on to the host's function in one aligned
   16-byte move, which faults on the game's stack at every call (the port
   runtime's fix-up then makes the move, a signal and two system calls each
   time). Those functions read each argument into a volatile local first
   (PORT_GAME_READ), one plain load of its own size an argument; a load of
   8 bytes or less is never an aligned 16-byte move, and the volatile
   copies cannot be joined into one. port/link/link_test.py's runtime
   check calls each with a stack that is 4 bytes off 16.

   Host code, built as port/link.py builds the port's C files (the host's
   own 32-bit ABI). An ELF host only: a Windows build links the game with
   a Microsoft C library, which has the console's meanings itself. */

#if defined(__ELF__)

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PORT_GAME __attribute__((force_align_arg_pointer, noinline, used))
#define PORT_GAME_CALLED() __asm__ __volatile__("" : : : "memory")
#define PORT_GAME_READ(type, name) type volatile name##_read = name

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

/* calloc and free: the default allocator and release of the game's zlib
   copy (src/zlib_inflate_streams.cpp), for a stream that brings none: count
   blocks of size bytes, all zero, or null when there is no room (the
   product too large included); and the release of such a block (null
   allowed). Only that pair calls them, so a block the game frees here is
   always one this calloc handed out; both are the host's heap. */

PORT_GAME void *port_game_calloc(size_t count, size_t size)
{
	void *result = calloc(count, size);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void port_game_free(void *address)
{
	free(address);
	PORT_GAME_CALLED();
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

/* strchr: the first place of a character, the zero at the end included,
   or null (whether a map name holds a path separator). strcpy: a text and
   its zero into a block of its length + 1 (the physics library's string
   copy). strncmp: at most count characters, up to the first zero, each
   compared as an unsigned byte. The game tests it for zero (session and
   map names), and one caller orders two gamertags by its sign
   (src/friends_and_clan_lists.cpp); both libraries compare unsigned bytes, so a
   letter past 127 sorts after every plain one on both. */

PORT_GAME char *port_game_strchr(const char *text, int character)
{
	char *result = strchr(text, character);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_strcpy(char *destination, const char *source)
{
	char *result = strcpy(destination, source);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_strncmp(const char *a, const char *b, size_t count)
{
	int result = strncmp(a, b, count);
	PORT_GAME_CALLED();
	return result;
}

/* atoi: the decimal number at the start of a text (white space and a sign
   before it), 0 when there is none: the length a received header gives
   (src/http_connection.cpp). A number that does not fit an int has no
   defined result; the host's library gives the nearest int. */

PORT_GAME int port_game_atoi(const char *text)
{
	int result = atoi(text);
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
   has clamped to [-1, 1] (src/clamped_arccosine.cpp), asin of a clamped
   value or of a radius over a longer distance. The last bits of a
   result are the host's (the console's library has its own algorithms;
   port/README.md, "Host differences"). No game file calls exp2 itself:
   clang would make it of pow(2.0, x) in optimised files, and the probe's
   flag keeps it at pow, as on Windows. */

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
		PORT_GAME_READ(double, x); \
		PORT_GAME_READ(double, y); \
		double result = name(x_read, y_read); \
		PORT_GAME_CALLED(); \
		return result; \
	}

PORT_GAME_MATH1(sqrt)
PORT_GAME_MATH1(sin)
PORT_GAME_MATH1(cos)
PORT_GAME_MATH1(tan)
PORT_GAME_MATH1(acos)
PORT_GAME_MATH1(asin)
PORT_GAME_MATH1(atan)
PORT_GAME_MATH1(exp)
PORT_GAME_MATH1(exp2)
PORT_GAME_MATH1(log)
PORT_GAME_MATH1(log10)
PORT_GAME_MATH1(floor)
PORT_GAME_MATH1(ceil)
PORT_GAME_MATH2(atan2)
PORT_GAME_MATH2(pow)
PORT_GAME_MATH2(fmod)

#undef PORT_GAME_MATH1
#undef PORT_GAME_MATH2

/* ----------------------------------------------------------------- files

   The game's files come from its fopen, the port's (port_fopen in
   port/compat/msvc_runtime.c: the console's path mapped to the host's),
   which hands back the host library's own FILE; these take it as it is.
   Two readers use them: the launch file (src/game_loop.cpp: "r", fscanf
   "%*s\n%*s\n" skips two words, tested for no field assigned, then fgets
   of up to 254 characters, the line's end kept, which the game cuts at
   its first CR, LF or tab itself; in a file that ends sooner fgets finds
   no line, so no name is read whatever fscanf answers there), and the
   debug file reader and writer (src/havok_stdio_reader.cpp,
   src/havok_stdio_writer.cpp: "rb" and "wb"; fread and fwrite of single bytes,
   a count of 0 or less taken as the end; fseek's origins 0, 1 and 2 and
   its result tested for zero; ftell, -1 on failure; fflush; fclose). The
   origins are the same numbers in both libraries. fscanf hands its
   argument list to the host's vfscanf. */

PORT_GAME int port_game_fclose(FILE *file)
{
	int result = fclose(file);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_fflush(FILE *file)
{
	int result = fflush(file);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME char *port_game_fgets(char *text, int count, FILE *file)
{
	char *result = fgets(text, count, file);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME size_t port_game_fread(void *data, size_t size, size_t count, FILE *file)
{
	PORT_GAME_READ(void *, data);
	PORT_GAME_READ(size_t, size);
	PORT_GAME_READ(size_t, count);
	PORT_GAME_READ(FILE *, file);
	size_t result = fread(data_read, size_read, count_read, file_read);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME size_t port_game_fwrite(const void *data, size_t size, size_t count, FILE *file)
{
	PORT_GAME_READ(const void *, data);
	PORT_GAME_READ(size_t, size);
	PORT_GAME_READ(size_t, count);
	PORT_GAME_READ(FILE *, file);
	size_t result = fwrite(data_read, size_read, count_read, file_read);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_fseek(FILE *file, long offset, int origin)
{
	int result = fseek(file, offset, origin);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME long port_game_ftell(FILE *file)
{
	long result = ftell(file);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_fscanf(FILE *file, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = vfscanf(file, format, arguments);
	va_end(arguments);
	PORT_GAME_CALLED();
	return result;
}

/* ----------------------------------------------------------------- print

   printf: the debug output's text ("%s", src/c_havok_debug_writer.cpp).
   sprintf: the network address as text, two hex digits and a separator a
   byte ("%02x%c", the last separator a zero; src/player_configuration_checks.cpp).
   vsprintf: the game's own variadic wrapper (src/havok_string_format_and_compare.cpp),
   called with "0x%x". None prints a floating-point number, the one place
   the two libraries print differently (the compiler layer's _vsnprintf has
   Microsoft's rules for those), so each is the host's own; the argument
   list goes on to the host's v- form (on 32-bit x86 a va_list is a plain
   pointer to the arguments in both ABIs). */

PORT_GAME int port_game_printf(const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = vprintf(format, arguments);
	va_end(arguments);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = vsprintf(buffer, format, arguments);
	va_end(arguments);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game_vsprintf(char *buffer, const char *format, va_list arguments)
{
	int result = vsprintf(buffer, format, arguments);
	PORT_GAME_CALLED();
	return result;
}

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

#if defined(PORT_GAME_RUNTIME_LINUX_NAMES)

/* ------------------------------------------- a Linux-named link's names

   Only in a link whose game objects carry the host's names (GCC, clang's
   linux target; port/link.py defines the macro for this file there). Those
   objects name a few more functions no game file defines, which the
   port's compiler gives Microsoft names and port/compat/msvc_runtime.c
   defines (operator new and delete, the 64-bit division helpers, a pure
   virtual slot), or makes no call for at all: the C++ library's start-up
   and guard calls, and floorf where port/compat/math.h's inline float form
   is not taken. Each is the host library's function, as above, and
   port/link/link_test.py's runtime check holds each to the host's own.

   floorf: the game's float floor (src/render_device.cpp's area corners).
   clang's linux target calls the library's floorf for it where the port's
   compiler and GCC expand port/compat/math.h's float form, floor in double
   rounded to float; a floor is a whole number, so the two are the same for
   every float. */

PORT_GAME float port_game_floorf(float x)
{
	float result = floorf(x);
	PORT_GAME_CALLED();
	return result;
}

/* operator new and new[]: a new-expression of the game's tests the result
   for null before it constructs (the port builds the game with
   -fcheck-new, as the console's code does: port/probe.py), so a failed
   allocation is null, as on the console and as msvc_runtime.c's operator
   new for the port's compiler. The host's plain operator new ends the
   program there instead (it throws, and the game's code has no handler);
   its nothrow form is the host library's function with the game's
   meaning, the same block otherwise. operator delete and delete[] take a
   block the new forms handed out (null allowed); the host's plain ones
   pair with the nothrow forms. */

extern const char port_game_host_nothrow __asm__("_ZSt7nothrow");
void *port_game_host_new(size_t size, const void *nothrow) __asm__("_ZnwjRKSt9nothrow_t");
void *port_game_host_new_array(size_t size, const void *nothrow) __asm__("_ZnajRKSt9nothrow_t");
void port_game_host_delete(void *block) __asm__("_ZdlPv");
void port_game_host_delete_array(void *block) __asm__("_ZdaPv");

PORT_GAME void *port_game__Znwj(size_t size)
{
	void *result = port_game_host_new(size, &port_game_host_nothrow);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void *port_game__Znaj(size_t size)
{
	void *result = port_game_host_new_array(size, &port_game_host_nothrow);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void port_game__ZdlPv(void *block)
{
	port_game_host_delete(block);
	PORT_GAME_CALLED();
}

PORT_GAME void port_game__ZdaPv(void *block)
{
	port_game_host_delete_array(block);
	PORT_GAME_CALLED();
}

/* The C++ ABI's start-up calls: __cxa_atexit registers a static object's
   destructor with its object and the image's handle (where the port's
   compiler calls atexit, above; the order is kept the same way), and
   __cxa_guard_acquire and __cxa_guard_release run a function's static
   initialiser once (4 game files). __cxa_pure_virtual fills a pure virtual
   function's slot: reached, it says so and ends the program, as
   msvc_runtime.c's _purecall does for the port's compiler. */

int __cxa_atexit(void (*function)(void *), void *object, void *image);
int __cxa_guard_acquire(void *guard);
void __cxa_guard_release(void *guard);
void __cxa_pure_virtual(void);

PORT_GAME int port_game___cxa_atexit(void (*function)(void *), void *object, void *image)
{
	int result = __cxa_atexit(function, object, image);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME int port_game___cxa_guard_acquire(void *guard)
{
	int result = __cxa_guard_acquire(guard);
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME void port_game___cxa_guard_release(void *guard)
{
	__cxa_guard_release(guard);
	PORT_GAME_CALLED();
}

PORT_GAME void port_game___cxa_pure_virtual(void)
{
	__cxa_pure_virtual();
	PORT_GAME_CALLED();
}

/* __divdi3 and __udivdi3: the quotient of two 64-bit integers, signed and
   unsigned, rounded toward zero (where the port's compiler calls
   msvc_runtime.c's _alldiv and _aulldiv; src/timing_counters_and_fixups.cpp,
   src/recent_players_cache.cpp). The host's compiler calls its own helpers for
   the division. */

PORT_GAME long long port_game___divdi3(long long dividend, long long divisor)
{
	PORT_GAME_READ(long long, dividend);
	PORT_GAME_READ(long long, divisor);
	long long result = dividend_read / divisor_read;
	PORT_GAME_CALLED();
	return result;
}

PORT_GAME unsigned long long port_game___udivdi3(unsigned long long dividend, unsigned long long divisor)
{
	PORT_GAME_READ(unsigned long long, dividend);
	PORT_GAME_READ(unsigned long long, divisor);
	unsigned long long result = dividend_read / divisor_read;
	PORT_GAME_CALLED();
	return result;
}

#endif /* PORT_GAME_RUNTIME_LINUX_NAMES */

#else

/* a translation unit must declare something */
typedef int port_game_runtime_unused;

#endif /* __ELF__ */
