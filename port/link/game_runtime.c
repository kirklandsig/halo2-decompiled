/* port/link/game_runtime.c: passes the game's library calls to the host
   libraries on Linux. Start with the PORT_GAME macros below. They show how
   each function prepares a call from the game's stack.

   For a plain C library name, port/link.py directs the game's calls to
   port_game_NAME, which calls the PC's NAME. The port's own code calls
   the PC's library directly (port/link/docs/names.md, "The game's C runtime
   calls"). port/compat handles functions whose behavior differs on the
   console, including rand, fopen, qsort and the wide text functions.

   The PORT_GAME_RUNTIME_LINUX_NAMES section at the end supplies extra
   calls for game objects with Linux names. These include C++ allocation
   and cleanup, initialization of static variables and 64-bit division.

   Why the calls come through here: the game's code keeps the stack aligned to 4
   bytes, and the PC's library may count on 16. Each function aligns the stack
   before it calls.

   The incoming arguments stay on the game's stack. The compiler assumes
   they are aligned. With 16 bytes or more of fixed arguments (two doubles
   or four pointers), it can copy them in one move that faults on a
   misaligned stack. Functions with at least 16 bytes of fixed arguments
   use PORT_GAME_READ to read each one separately. Functions with
   variable arguments pass those arguments on as a list.

   The comments say what the game relies on. check_runtime in
   port/linker/tests/linux_names.py tests the calls the compiler makes, from a
   stack that is 4 bytes off 16 where that matters. On Windows this file
   supplies no functions. */

#if defined(__ELF__)

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* a function that aligns the stack when it is entered */
#define PORT_GAME __attribute__((force_align_arg_pointer, noinline, used))
/* Put this after a call of the PC's library. It keeps the compiler from turning
   a call at the end of a function into a jump, which would leave the PC's
   function on the game's stack. */
#define PORT_GAME_CALLED() __asm__ __volatile__("" : : : "memory")
/* NAME_read: the argument NAME, read by a load of its own, which the compiler
   cannot join with the next one. Even after stack realignment, clang assumes
   16-byte alignment for incoming arguments. On a misaligned stack each
   combined load faults. port/runtime/sse_fixup.c carries it out instead, which
   costs a signal and usually two system calls. The pipe fallback costs more. */
#define PORT_GAME_READ(type, name) type volatile name##_read = name

/* ---------------------------------------------------------------- memory

   memset: the game's own clears, and those the compiler writes for a structure
   that is zeroed. memcpy: only the copies the compiler writes for a structure that
   is assigned, which never overlap. The game's own calls go to port_memcpy_forward
   for constant sizes and port_memcpy otherwise (port/compat/string.h).
   memmove: overlapping blocks, lists shifted in place.
   memcmp: the recent players cache uses its sign too. */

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

/* calloc and free: what the game's zlib takes its memory with where a stream
   brings no allocator (src/base/zlib_inflate_streams.cpp). Zeroed, or null when there
   is no room. Nothing else in the game calls the two, so what is freed here came
   from this calloc. */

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

   All have the C standard's meaning, in the console's library as in the PC's.
   strcmp: the game asks only whether the result is zero. strncpy: the rest of the
   field is filled with zeros, and a text as long as the field gets none, which is
   how the game keeps its fixed fields. strrchr: a path's last separator. strspn
   and strpbrk: the words of the font list and of the text parser. */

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

/* strchr: whether a map's name holds a path separator. strcpy: the physics
   library's copy of a text, into a block of the right size. strncmp: whether the
   names of sessions and maps are equal; the friends list
   (src/network/online/friends_and_clan_lists.cpp) sorts by its sign too. Both libraries compare
   unsigned bytes, so a letter past 127 comes after the plain ones on both. */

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

/* atoi: the length that a received header gives (src/network/online/http_connection.cpp), 0
   where there is no number. For one too large the PC's library gives the nearest
   int; the C standard leaves that open. */

PORT_GAME int port_game_atoi(const char *text)
{
	int result = atoi(text);
	PORT_GAME_CALLED();
	return result;
}

/* ------------------------------------------------------------------ math

   The C standard's functions of doubles; port/compat/math.h makes the game's float
   forms of them. The last bits of a result are the PC's (port/compat/docs/c_library.md, "Host
   differences"). Sines, arc tangents and logarithms are not here: math.h there
   writes the processor's instructions for them. No game file calls exp2: clang
   writes it for pow(2.0, x) unless a flag of port/probe.py stops it, and a link
   without that flag finds it here. */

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
PORT_GAME_MATH1(exp)
PORT_GAME_MATH1(exp2)
PORT_GAME_MATH1(floor)
PORT_GAME_MATH1(ceil)
PORT_GAME_MATH2(pow)
PORT_GAME_MATH2(fmod)

#undef PORT_GAME_MATH1
#undef PORT_GAME_MATH2

/* ----------------------------------------------------------------- files

   The game's fopen is the port's (port_fopen, port/compat/msvc_runtime.c), which
   maps the console's path and gives back a FILE of the PC's library.
   Two parts of the game read and write with these:
   - the launch file (src/main/game_loop.cpp): fscanf skips two words and the
     whitespace after them. It assigns nothing. If it returns zero, fgets reads
     up to 254 characters, stopping after a newline or at the end of the file.
     If no text remains, the game gets no script name whatever fscanf returns.
   - the physics library's debug files (src/physics_library/base/physlib_stdio_reader.cpp,
     src/physics_library/base/physlib_stdio_writer.cpp): single bytes, where a count of 0 is the end, and
     fseek from the start, the place and the end, whose numbers are the same in
     both libraries. */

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

   printf: the physics library's debug text (src/physics_library/base/physlib_debug_writer.cpp). sprintf: a
   player identity in hex digits (src/players/player_configuration_checks.cpp). vsprintf: a
   number in hex digits (src/physics_library/base/physlib_string_format_and_compare.cpp). The two libraries
   print floating-point numbers differently, but none of these calls prints one.
   Calls that print one use _vsnprintf or _vsnwprintf
   (port/compat/runtime/print.h). An argument list is a plain pointer to the
   arguments on both sides. */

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

   time: seconds since 1970, a random seed and the time stamps of network sessions.
   The console's time_t is a long; the PC's may be wider and is cut to one.
   The game always passes null for the pointer (port/compat/time.h).

   atexit: the compiler writes it for each static object of the game that has a
   destructor, before main starts. port/link/start.cpp relies on that order to
   leave them unrun. */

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

   Only in a link whose game objects carry Linux names: GCC's, or that of clang's
   linux target. port/link.py defines the macro for this file there. Such objects
   call a few functions more. For the port's own compiler those have Microsoft
   names and are in port/compat/msvc_runtime.c, or no call is made at all.

   floorf: clang's linux target calls it where the others take the float form of
   floor in port/compat/math.h. A floor is a whole number, so both give the same
   float. In src/rendering/render_device.cpp, lens_flare_draw_test_quad rounds the corners
   down before it computes the area of the visibility test. */

PORT_GAME float port_game_floorf(float x)
{
	float result = floorf(x);
	PORT_GAME_CALLED();
	return result;
}

/* operator new and new[]: null when there is no memory, which the game tests for
   (-fcheck-new, port/probe.py). The PC's plain ones throw and so end the program;
   its nothrow forms give null. operator delete and delete[]: the PC's plain ones,
   which take the blocks of both. Both delete forms also accept null. */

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

/* These functions handle calls that g++ and clang generate for C++ code.
   __cxa_atexit registers a destructor where the port's compiler uses
   atexit (above). A nonzero result from __cxa_guard_acquire tells the
   caller to initialize a function's static variable. __cxa_guard_release
   marks that initialization complete so it runs only once.
   __cxa_pure_virtual fills the slot of a function that a class only
   declares. If called, it reports the problem and ends the program. */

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
   unsigned. (The division below becomes a call of the PC's function of that
   name.) */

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
