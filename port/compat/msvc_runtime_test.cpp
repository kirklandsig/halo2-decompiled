/* port/compat/msvc_runtime_test.cpp: a check of the port's C runtime as the
   game reaches it. It is compiled like a game file (port/compat's headers,
   the game's compiler flags, the fastcall default where the compiler has
   one), linked with msvc_runtime.c and the host's C library, and run; it
   prints each failing check and exits non-zero if any fails. port/probe.py
   --runtime builds and runs it in each mode, and with --target msvc as a
   Windows program, linked with a Windows C library (--wine runs it). Only
   names the game itself uses are called, but for the few the test needs
   for itself, which it declares below: the runtime's own questions about a
   block (port_operator_new_owns), about the __assume(0) places reached
   (port_assume_places) and about the type checks' reports
   (port_bool_places, port_call_types, port_cast_places), the stand-in for the platform's path
   mapping, and getenv, which chooses the test's other modes.

   The second mode (the environment variable PORT_RUNTIME_TEST set to
   delete-pool-object, for a build whose operator delete is the runtime's)
   releases an object that lies in a pool with delete: the runtime must
   refuse it with its message and stop the program. The third mode
   (PORT_RUNTIME_TEST=assume-stop with HALO2_PORT_ASSUME_STOP=1) reaches an
   __assume(0): the runtime must report it and stop there. probe.py runs
   both after the checks and reads the messages, and checks that the first
   run reported each __assume(0) place it reached once. The fourth mode
   (PORT_RUNTIME_TEST=type-checks, in a second build of this file with
   HALO2_PORT_TYPE_CHECKS=1,float,stack) reads bools that hold 2 and 3 and calls
   functions through a pointer of another type, and converts floats that 32
   bits cannot hold: the runtime must report each once and the program must
   go on as it does without the checks. The fifth
   (PORT_RUNTIME_TEST=stack-check, the same build) writes past a variable of
   its own: the runtime must report it and stop the program. */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <wchar.h>
#include <float.h>
#include <time.h>
#if defined(__clang__)
#include <xmmintrin.h>
#endif
#include <new>

#include "../../src/array_sort.cpp" /* the game's own sort, against which the port's is held */
#if !defined(__ELF__)
extern "C" double __cdecl exp2(double power);
#endif

static int failures;
static int checks;

static void check(int ok, const char *what, int line)
{
	checks++;
	if (!ok) {
		failures++;
		printf("FAIL line %d: %s\n", line, what);
	}
}
#define CHECK(e) check((e) ? 1 : 0, #e, __LINE__)

/* the game's own wrappers have this shape (unicode_strings.cpp) */
static int __cdecl narrow_print(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int result = _vsnprintf(buffer, count, format, arguments);
	va_end(arguments);
	return result;
}

static int __cdecl wide_print(wchar_t *buffer, size_t count, const wchar_t *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int result = _vsnwprintf(buffer, count, format, arguments);
	va_end(arguments);
	return result;
}

/* a double from its bits: infinity and the NaNs, passed as the game would
   pass them */
static double from_bits(unsigned __int64 bits)
{
	double value;
	memcpy(&value, &bits, sizeof(value));
	return value;
}

/* 16-bit text from ASCII, so the checks do not depend on how a compiler
   types L"" */
static const wchar_t *w(const char *text)
{
	static wchar_t pool[8][128];
	static int next;
	wchar_t *out = pool[next++ & 7];
	size_t i = 0;
	for (; text[i]; i++)
		out[i] = (wchar_t)(unsigned char)text[i];
	out[i] = 0;
	return out;
}

static int same_wide(const wchar_t *a, const char *b)
{
	for (; *b; a++, b++)
		if (*a != (wchar_t)(unsigned char)*b)
			return 0;
	return *a == 0;
}

static int __cdecl compare_longs(const void *a, const void *b)
{
	long x = *(const long *)a, y = *(const long *)b;
	return x < y ? -1 : x > y;
}

/* ------------------------------------------------------------------------
   The sort (the game's qsort is the runtime's own on every host). */

/* an element with its key and the place it had before the sort */
struct sort_item
{
	long key;
	long order;
};

/* a wider element, sorted through the heap's room when there are many */
struct sort_wide
{
	long key;
	long order;
	long payload[8];
};

/* the test's own generator, so every host sorts the same arrays (and the
   rand check below still starts from rand's first value) */
static unsigned long sort_seed = 261;

static unsigned long sort_random(void)
{
	sort_seed = (sort_seed * 1103515245u + 12345u) & 0xffffffffu;
	return sort_seed >> 8;
}

static long sort_calls;

static int __cdecl sort_by_key(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	sort_calls++;
	return x < y ? -1 : x > y;
}

/* compare functions that never answer 0, as two of the game's: -1 for
   equal keys (the AI's tracking candidates), 1 for equal keys (its prop
   candidates) */
static int __cdecl sort_equal_as_less(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	return x > y ? 1 : -1;
}

static int __cdecl sort_equal_as_greater(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	return x < y ? -1 : 1;
}

/* no order at all: -1, 0 or 1 at random */
static int __cdecl sort_at_random(const void *a, const void *b)
{
	(void)a;
	(void)b;
	return (int)(sort_random() % 3) - 1;
}

/* the lobby's compare: the elements are player indices, the key is the
   player's team (session_lobby_screen.cpp) */
static const char sort_teams[8] = {1, 0, 1, 0, 0, 1, 1, 0};

static int __cdecl sort_by_team(const void *a, const void *b)
{
	char x = sort_teams[*(const long *)a], y = sort_teams[*(const long *)b];
	return x > y ? 1 : x < y ? -1 : 0;
}

static int __cdecl sort_by_first_byte(const void *a, const void *b)
{
	unsigned char x = *(const unsigned char *)a, y = *(const unsigned char *)b;
	return x < y ? -1 : x > y;
}

/* the game's own sort, made after the console's library's
   (src/array_sort.cpp): of up to eight elements it leaves the order that
   the library does. Its compare function says whether one goes after
   another, so the test's function goes along as the sort's context */
typedef int (__cdecl *sort_compare)(const void *, const void *);
static bool __stdcall sort_goes_after(const void *a, const void *b, const void *context)
{
	return ((sort_compare)context)(a, b) > 0;
}

/* the array under test lies between two guard zones, which no sort may
   touch */
#define SORT_MOST 2000
#define SORT_GUARD 16
static sort_item sort_storage[SORT_GUARD + SORT_MOST + SORT_GUARD];
static sort_item *const sort_array = sort_storage + SORT_GUARD;
static sort_wide sort_wide_storage[2 + 600 + 2];
static unsigned char sort_bytes[8 + 3 * 300 + 8];

static void sort_fill(long count, long keys)
{
	for (long i = 0; i < SORT_GUARD; i++) {
		sort_storage[i].key = sort_storage[i].order = 0x5a5a5a5a;
		sort_array[count + i].key = sort_array[count + i].order = 0x5a5a5a5a;
	}
	for (long i = 0; i < count; i++) {
		sort_array[i].key = (long)(sort_random() % (unsigned long)keys);
		sort_array[i].order = i;
	}
}

static int sort_guards_whole(long count)
{
	for (long i = 0; i < SORT_GUARD; i++)
		if (sort_storage[i].key != 0x5a5a5a5a || sort_storage[i].order != 0x5a5a5a5a ||
		    sort_array[count + i].key != 0x5a5a5a5a || sort_array[count + i].order != 0x5a5a5a5a)
			return 0;
	return 1;
}

/* every element of the array is there once (by its first place) */
static int sort_elements_whole(long count)
{
	static char seen[SORT_MOST];
	memset(seen, 0, sizeof(seen));
	for (long i = 0; i < count; i++) {
		long order = sort_array[i].order;
		if (order < 0 || order >= count || seen[order])
			return 0;
		seen[order] = 1;
	}
	return 1;
}

/* a count for one random array: mostly short, as the game's lists are, and
   one in ten up to the longest (the network priority list's 2,000) */
static long sort_count(long round)
{
	return 2 + (long)(sort_random() % (round % 10 == 9 ? SORT_MOST - 1 : 38));
}

static void sort_checks(void)
{
	/* the lobby's case: players 0 to 7 in join order on teams 1 0 1 0 0 1
	   1 0, sorted by team; and the first four of them, two on each side */
	{
		long players[8] = {0, 1, 2, 3, 4, 5, 6, 7}, four[4] = {0, 1, 2, 3};
		static const long sorted[8] = {1, 4, 3, 7, 5, 6, 2, 0}, sorted_four[4] = {1, 3, 2, 0};
		qsort(players, 8, sizeof(long), sort_by_team);
		CHECK(!memcmp(players, sorted, sizeof(sorted)));
		qsort(four, 4, sizeof(long), sort_by_team);
		CHECK(!memcmp(four, sorted_four, sizeof(sorted_four)));
	}
	/* up to eight elements: the order the game's own sort leaves, with every
	   kind of compare function the game has, one without any order among
	   them */
	{
		static const sort_compare compares[4] = {sort_by_key, sort_equal_as_less, sort_equal_as_greater, sort_at_random};
		static sort_item theirs[8];
		for (int kind = 0; kind < 4; kind++) {
			long same = 0, rounds = 7000;
			for (long round = 0; round < rounds; round++) {
				long count = 2 + round % 7;
				unsigned long seed;
				sort_fill(count, 4);
				memcpy(theirs, sort_array, count * sizeof(sort_item));
				seed = sort_seed;
				array_quicksort(theirs, count, sizeof(sort_item), sort_goes_after, (const void *)compares[kind]);
				sort_seed = seed;
				qsort(sort_array, count, sizeof(sort_item), compares[kind]);
				same += !memcmp(theirs, sort_array, count * sizeof(sort_item)) && sort_guards_whole(count);
			}
			CHECK(same == rounds);
		}
	}
	/* random arrays with few keys: sorted, equal elements of more than eight
	   in their first order, every element there once, nothing outside the
	   array written */
	{
		long sorted = 0, stable = 0, whole = 0, rounds = 10000;
		for (long round = 0; round < rounds; round++) {
			long count = sort_count(round);
			int in_order = 1, kept = 1;
			sort_fill(count, 4);
			qsort(sort_array, count, sizeof(sort_item), sort_by_key);
			for (long i = 1; i < count; i++) {
				if (sort_array[i - 1].key > sort_array[i].key)
					in_order = 0;
				if (count > 8 && sort_array[i - 1].key == sort_array[i].key &&
				    sort_array[i - 1].order > sort_array[i].order)
					kept = 0;
			}
			sorted += in_order;
			stable += kept;
			whole += sort_elements_whole(count) && sort_guards_whole(count);
		}
		CHECK(sorted == rounds);
		CHECK(stable == rounds);
		CHECK(whole == rounds);
	}
	/* more than eight: a compare that answers -1 for equal elements keeps
	   their first order, and one that answers 1 reverses it exactly: the
	   compare function gets the earlier element first, on every host */
	{
		long kept = 0, reversed = 0, rounds = 10000;
		for (long round = 0; round < rounds; round++) {
			long count = 9 + sort_count(round) % (SORT_MOST - 9);
			int first_order = 1, last_order = 1;
			sort_fill(count, 4);
			qsort(sort_array, count, sizeof(sort_item), sort_equal_as_less);
			for (long i = 1; i < count; i++)
				if (sort_array[i - 1].key > sort_array[i].key ||
				    (sort_array[i - 1].key == sort_array[i].key &&
				     sort_array[i - 1].order > sort_array[i].order))
					first_order = 0;
			kept += first_order && sort_guards_whole(count);
			sort_fill(count, 4);
			qsort(sort_array, count, sizeof(sort_item), sort_equal_as_greater);
			for (long i = 1; i < count; i++)
				if (sort_array[i - 1].key > sort_array[i].key ||
				    (sort_array[i - 1].key == sort_array[i].key &&
				     sort_array[i - 1].order < sort_array[i].order))
					last_order = 0;
			reversed += last_order && sort_guards_whole(count);
		}
		CHECK(kept == rounds);
		CHECK(reversed == rounds);
	}
	/* a compare that answers at random: every element is still there once
	   and nothing outside the array is written */
	{
		long whole = 0, rounds = 10000;
		for (long round = 0; round < rounds; round++) {
			long count = sort_count(round);
			sort_fill(count, 4);
			qsort(sort_array, count, sizeof(sort_item), sort_at_random);
			whole += sort_elements_whole(count) && sort_guards_whole(count);
		}
		CHECK(whole == rounds);
	}
	/* no elements, or one: the compare function is not called */
	{
		sort_fill(1, 4);
		sort_calls = 0;
		qsort(sort_array, 0, sizeof(sort_item), sort_by_key);
		qsort(sort_array, 1, sizeof(sort_item), sort_by_key);
		CHECK(sort_calls == 0 && sort_array[0].order == 0 && sort_guards_whole(1));
	}
	/* wide elements, enough of them that the merge's room comes from the
	   heap: whole elements move, in a stable order */
	{
		long right = 0, rounds = 200;
		for (long round = 0; round < rounds; round++) {
			long count = 100 + (long)(sort_random() % 501);
			sort_wide *wide = sort_wide_storage + 2;
			int ok = 1;
			memset(sort_wide_storage, 0x5a, sizeof(sort_wide_storage));
			for (long i = 0; i < count; i++) {
				wide[i].key = (long)(sort_random() % 7);
				wide[i].order = i;
				for (long k = 0; k < 8; k++)
					wide[i].payload[k] = i * 31 + k;
			}
			qsort(wide, count, sizeof(sort_wide), sort_by_key);
			for (long i = 0; i < count; i++) {
				if (i && (wide[i - 1].key > wide[i].key ||
				          (wide[i - 1].key == wide[i].key && wide[i - 1].order > wide[i].order)))
					ok = 0;
				for (long k = 0; k < 8; k++)
					if (wide[i].payload[k] != wide[i].order * 31 + k)
						ok = 0;
			}
			for (long i = 0; i < 2 * (long)sizeof(sort_wide); i++)
				if (((unsigned char *)sort_wide_storage)[i] != 0x5a ||
				    ((unsigned char *)(wide + count))[i] != 0x5a)
					ok = 0;
			right += ok;
		}
		CHECK(right == rounds);
	}
	/* elements of an odd size (3 bytes: a key and a 16-bit place): up to eight
	   as the game's own sort leaves them, more in a stable order */
	{
		long right = 0, rounds = 1000;
		for (long round = 0; round < rounds; round++) {
			long count = 2 + (long)(sort_random() % 299);
			unsigned char *bytes = sort_bytes + 8, theirs[24];
			int ok = 1;
			if (round < 70)
				count = 2 + round % 7;
			memset(sort_bytes, 0x5a, sizeof(sort_bytes));
			for (long i = 0; i < count; i++) {
				bytes[i * 3] = (unsigned char)(sort_random() % 5);
				bytes[i * 3 + 1] = (unsigned char)i;
				bytes[i * 3 + 2] = (unsigned char)(i >> 8);
			}
			if (count <= 8) {
				memcpy(theirs, bytes, count * 3);
				array_quicksort(theirs, count, 3, sort_goes_after, (const void *)sort_by_first_byte);
			}
			qsort(bytes, count, 3, sort_by_first_byte);
			if (count <= 8)
				ok = !memcmp(theirs, bytes, count * 3);
			for (long i = 1; i < count && count > 8; i++) {
				long before = bytes[i * 3 - 2] | bytes[i * 3 - 1] << 8;
				long after = bytes[i * 3 + 1] | bytes[i * 3 + 2] << 8;
				if (bytes[i * 3 - 3] > bytes[i * 3] || (bytes[i * 3 - 3] == bytes[i * 3] && before > after))
					ok = 0;
			}
			for (long i = 0; i < 8; i++)
				if (sort_bytes[i] != 0x5a || bytes[count * 3 + i] != 0x5a)
					ok = 0;
			right += ok;
		}
		CHECK(right == rounds);
	}
}

#if defined(__i386__) /* no other processor has this unit */
static unsigned short x87_control_word(void)
{
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	return word;
}

/* 1 / 0 on the x87 unit (masked, so it only raises the status flag) */
static void x87_divide_by_zero(void)
{
	static double zero = 0.0;
	__asm__ __volatile__("fld1\n\tfdivl %0\n\tfstp %%st(0)" : : "m"(zero) : "st");
}
#endif

/* a frame over 4 KB: on the msvc targets clang probes it with _chkstk,
   which must keep the register arguments */
static long large_frame(long a, long b)
{
	volatile char block[64 * 1024];
	for (long i = 0; i < (long)sizeof(block); i += 4096)
		block[i] = (char)i;
	block[sizeof(block) - 1] = 7;
	return a * 1000 + b + block[sizeof(block) - 1] + block[4096];
}

struct constructed
{
	long value;
	constructed() : value(42) {}
};

/* Is this build's operator delete the runtime's? It is where the compiler
   names the allocation functions as Microsoft's compiler does (clang's
   msvc targets, which define _MSC_VER); a GCC or clang linux build calls
   the host C++ library's instead, and the runtime's are not in its link. */
#if defined(_MSC_VER)
#define PORT_TEST_RUNTIME_HEAP 1
/* the runtime's own question: did operator new hand this address out, and
   has operator delete not taken it back? */
extern "C" int __cdecl port_operator_new_owns(const void *block);
/* and how many blocks its table holds */
extern "C" size_t __cdecl port_operator_new_blocks(void);
#else
#define PORT_TEST_RUNTIME_HEAP 0
#endif

/* the C library's, to choose the test's mode; the game does not call it,
   so port/compat's stdlib.h does not declare it */
extern "C" char *__cdecl getenv(const char *name);

/* The second mode: an object constructed in a pool (static storage here,
   as the game's pools are blocks of its own) is released with delete, as
   a class does whose deleting destructor reaches operator delete instead
   of the pool's release. The runtime's operator delete must refuse the
   address and stop the program; a return from it is the failure. The
   object's address is printed first, for probe.py to find in the
   message. */
static int delete_pool_object(void)
{
	static long pool[64];
	constructed *volatile object = new (pool + 8) constructed;
	printf("%08lX\n", (unsigned long)object);
	fflush(0);
	delete object;
	printf("operator delete returned\n");
	return 1;
}

/* __assume(0) as the game writes it, reached (msvc.h). Microsoft's compiler
   leaves out the test for "none of the cases", so the console runs one of
   them; the port reports the place and goes on with the next statement. The
   second form is src/contrail_rendering.cpp's: the default stands before a case
   and falls into it. */
extern "C" int __cdecl port_assume_places(void) PORT_RUNTIME(assume_places);

static int assume_after_cases(int value)
{
	int result = 0;
	switch (value) {
	case 1:
		result = 1;
		break;
	case 2:
		result = 2;
		break;
	default:
		__assume(0);
	}
	return result + 10;
}

static int assume_before_case(int value)
{
	int result = 0;
	switch (value) {
	case 2:
		result = 2;
		break;
	default:
		__assume(0);

	case 1:
		result = 1;
		break;
	}
	return result + 20;
}

static int assume_calls;

static int assume_touch(void)
{
	assume_calls++;
	return 0;
}

#if defined(__clang__)
/* what clang's optimiser takes for impossible and the game does (the port's
   flags take it back, port/probe.py's CLANG_COMMON): an __assume(0) at the
   end of a function that returns a value, a test of "this" for null, a value
   read by another type than it was written with, a sum that wraps. Never
   expanded, so that the compiler cannot answer them from the call. */
__declspec(noinline) static int assume_at_end(int value)
{
	switch (value) {
	case 1:
		return 1;
	case 2:
		return 2;
	default:
		__assume(0);
	}
}

struct null_this
{
	int value;
	__declspec(noinline) int get()
	{
		if (!this)
			return -1;
		return value;
	}
};

__declspec(noinline) static long read_as_long(float *number, long *bits)
{
	*bits = 1;
	*number = 2.0f;
	return *bits;
}

__declspec(noinline) static int sum_is_larger(long value)
{
	return value + 1 > value;
}

/* a vector that does not lie on a 16-byte boundary (-fmax-type-align): the
   read and the sum may not be the instructions that fault there */
__declspec(noinline) static float sum_of_vectors(__m128 const *vectors)
{
	__m128 sum = _mm_add_ps(vectors[0], vectors[1]);
	return sum.m128_f32[0] + sum.m128_f32[3];
}
#endif

/* the third mode: an __assume(0) reached with HALO2_PORT_ASSUME_STOP set
   must not return */
static int reach_assume(void)
{
	volatile int value = 7;
	int result = assume_after_cases(value);
	printf("__assume(0) returned (%d)\n", result);
	return 1;
}

/* the fourth mode: what clang's checks of a bool's value and of a call's
   type report (HALO2_PORT_TYPE_CHECKS). Microsoft's compiler takes a bool
   that holds 2 for true, clang, which tests the lowest bit, for false; and
   a pointer handed on as a bool keeps its 4 bytes only on the console. */
extern "C" int __cdecl port_bool_places(void) PORT_RUNTIME(bool_places);
extern "C" int __cdecl port_call_types(void) PORT_RUNTIME(call_types);
extern "C" int __cdecl port_cast_places(void) PORT_RUNTIME(cast_places);

struct type_check_pair
{
	char first;
	bool second;
};

static int type_check_even(type_check_pair const *pair)
{
	return pair->second ? 1 : 0; /* holds 2 */
}

static int type_check_odd(type_check_pair const *pair)
{
	return pair->second ? 1 : 0; /* holds 3, and 1 */
}

static int type_check_both(type_check_pair const *pair)
{
	return pair->second ? 1 : 0; /* holds 5 first, then 4: both reported */
}

static short __stdcall type_check_pointer(long value, type_check_pair const *pair)
{
	return (short)value;
}

static short __stdcall type_check_long(long value, long other)
{
	return (short)(value + 1);
}

static short __stdcall type_check_bool(long value, bool other)
{
	return (short)(value + 2);
}

typedef short (__stdcall *t_type_check)(long value, bool other);

/* a float that 32 bits cannot hold becomes another integer on the console's
   x87 unit than here: reported once a place; one that they can hold is not,
   whatever the type can */
static long type_check_long_of(float value)
{
	return (long)value;
}

static unsigned long type_check_unsigned_of(double value)
{
	return (unsigned long)value;
}

static unsigned char type_check_byte_of(float value)
{
	return (unsigned char)value;
}

static int reach_type_checks(void)
{
	static t_type_check volatile table[3] = {
		(t_type_check)type_check_pointer, (t_type_check)type_check_long, type_check_bool
	};
	type_check_pair pair;
	int i, sum = 0, read = 0;
	pair.first = 0;
	for (i = 0; i < 2; i++) {
		*((char volatile *)&pair + 1) = 2;
		read = read * 10 + type_check_even(&pair);
		*((char volatile *)&pair + 1) = 3;
		read = read * 10 + type_check_odd(&pair);
		*((char volatile *)&pair + 1) = 1;
		read = read * 10 + type_check_odd(&pair);
	}
	for (i = 0; i < 4; i++) {
		*((char volatile *)&pair + 1) = (char)(5 - i % 2);
		read = read * 10 + type_check_both(&pair);
	}
	for (i = 0; i < 6; i++)
		sum += table[i % 3](i, true);
	{
		static const float volatile floats[5] = {2147483520.0f, -2147483648.0f, 2147483648.0f, 3e9f, -5e9f};
		static const double volatile doubles[5] = {-1.0, -2147483648.5, 4294967295.0, 1e30, 0.0};
		static const float volatile bytes[4] = {-1.0f, 256.0f, 1e6f, 2147483648.0f};
		for (i = 0; i < 5; i++) {
			type_check_long_of(floats[i]);
			type_check_unsigned_of(doubles[i]);
			if (i < 4)
				type_check_byte_of(bytes[i]);
		}
	}
	printf("type checks: reads %010d, sum %d, bool reports %d, call reports %d, float reports %d\n",
	       read, sum, port_bool_places(), port_call_types(), port_cast_places());
	return 0;
}

/* A stand-in for the platform runtime's console path mapping, which the
   runtime's fopen calls when it is linked (it is not a game name): the
   console's d:\ is build/port/ here, and any other name stays as it is. */
extern "C" int __cdecl port_host_path(const char *console_path, char *host_path, size_t size)
{
	const char *rest = console_path;
	size_t length = 0;
	if ((rest[0] == 'd' || rest[0] == 'D') && rest[1] == ':' && rest[2] == '\\') {
		strcpy(host_path, "build/port/");
		length = strlen(host_path);
		rest += 3;
	}
	for (; *rest; rest++) {
		if (length + 1 >= size)
			return -1;
		host_path[length++] = *rest == '\\' ? '/' : *rest;
	}
	host_path[length] = 0;
	return 0;
}

/* a global object with a constructor and a destructor: the first runs
   before main, the second at exit, registered with the C library */
static int global_constructed;
struct global_object
{
	global_object() { global_constructed = 1; }
	~global_object() { global_constructed = 2; }
};
static global_object the_global_object;

/* The fifth mode. A structure of 6 bytes handed to a function that fills 16:
   on the console the first 8 lie in the structure's own stack slots, here
   the bytes after the 6 are the caller's frame. */
struct stack_check_short
{
	char bytes[4];
	short value;
};

static void stack_check_fill(long volatile *longs, int count)
{
	int i;
	for (i = 0; i < count; i++)
		longs[i] = 0;
}

static int stack_check_frame(int count)
{
	static void (*volatile fill)(long volatile *, int) = stack_check_fill;
	stack_check_short result;
	fill((long volatile *)&result, count);
	return result.value;
}

static int reach_stack_check(void)
{
	static int (*volatile frame)(int) = stack_check_frame;
	printf("stack check: inside %d\n", frame(1) & 0);
	fflush(0);
	printf("stack check: the function returned %d\n", frame(4));
	return 0;
}

#if defined(__ELF__) && defined(__i386__)
/* The division helpers called as the game's code calls them, from a stack
   that is 4-byte aligned only (an ELF host, where msvc_runtime.c defines
   them). skewed_call calls FUNCTION, a standard call that takes two 8-byte
   arguments, with its arguments 4 bytes past a 16-byte boundary, and
   stores the address they start at in *STACK; it is a plain call itself.
   No SSE fix-up is in this program, so a helper that took its arguments
   for 16-byte aligned with an aligned move would end the test with a
   fault here (msvc_runtime.c's PORT_DIVISION_READ). The helpers are named
   by their own names, for their addresses alone. */
extern "C" unsigned long long __cdecl skewed_call(void *function, unsigned long long first,
                                                  unsigned long long second, unsigned long *stack)
	__asm__("port_test_skewed_call");
extern "C" void helper_alldiv(void) __asm__("_alldiv");
extern "C" void helper_aulldiv(void) __asm__("_aulldiv");
extern "C" void helper_allrem(void) __asm__("_allrem");
extern "C" void helper_aullrem(void) __asm__("_aullrem");
__asm__(".pushsection .text\n"
        ".p2align 4\n"
        "port_test_skewed_call:\n"
        "\tpushl %ebp\n"
        "\tmovl %esp, %ebp\n"
        "\tandl $-16, %esp\n"         /* a boundary */
        "\tsubl $12, %esp\n"          /* 4 past it, as the 16 bytes pushed leave it */
        "\tpushl 24(%ebp)\n"          /* the second argument, its high word first */
        "\tpushl 20(%ebp)\n"
        "\tpushl 16(%ebp)\n"          /* the first */
        "\tpushl 12(%ebp)\n"
        "\tmovl 28(%ebp), %eax\n"
        "\tmovl %esp, (%eax)\n"       /* where the arguments start */
        "\tcall *8(%ebp)\n"           /* it takes its 16 bytes off itself */
        "\tmovl %ebp, %esp\n"
        "\tpopl %ebp\n"
        "\tret\n"
        ".popsection\n");
#endif

int main()
{
	char text[64];
	wchar_t wide[64];
	int result;

	{
		const char *mode = getenv("PORT_RUNTIME_TEST");
		if (mode && !strcmp(mode, "delete-pool-object"))
			return delete_pool_object();
		if (mode && !strcmp(mode, "assume-stop"))
			return reach_assume();
		if (mode && !strcmp(mode, "type-checks"))
			return reach_type_checks();
		if (mode && !strcmp(mode, "stack-check"))
			return reach_stack_check();
	}

	/* _vsnprintf: bound and result */
	memset(text, '#', sizeof(text));
	result = narrow_print(text, 10, "abc");
	CHECK(result == 3 && !strcmp(text, "abc"));
	memset(text, '#', sizeof(text));
	result = narrow_print(text, 4, "abcd");
	CHECK(result == 4 && !strncmp(text, "abcd", 4) && text[4] == '#');
	memset(text, '#', sizeof(text));
	result = narrow_print(text, 4, "abcdef");
	CHECK(result == -1 && !strncmp(text, "abcd", 4) && text[4] == '#');

	/* _vsnprintf: conversions */
	narrow_print(text, sizeof(text), "%d|%5d|%-5d|%05d|%x|%X|%u", -12, 34, 56, 78, 255, 255, 7u);
	CHECK(!strcmp(text, "-12|   34|56   |00078|ff|FF|7"));
	narrow_print(text, sizeof(text), "%I64d %lld %I64x", (__int64)-5000000000LL, 6000000000LL, (__int64)0x123456789aLL);
	CHECK(!strcmp(text, "-5000000000 6000000000 123456789a"));
	narrow_print(text, sizeof(text), "%e|%g|%.2E|%12.3e|%-12.1e|", 15.0, 1e10, 0.000125, -2.5, 3.0);
	CHECK(!strcmp(text, "1.500000e+001|1e+010|1.25E-004| -2.500e+000|3.0e+000    |"));
	narrow_print(text, sizeof(text), "%.1f|%6.2f|%06.1f|%g", 2.75, 3.14159, -1.5, 0.5);
	CHECK(!strcmp(text, "2.8|  3.14|-001.5|0.5"));
	narrow_print(text, sizeof(text), "%s|%5s|%-5s|%.2s|%c|%%", (const char *)0, "ab", "cd", "efgh", 'z');
	CHECK(!strcmp(text, "(null)|   ab|cd   |ef|z|%"));
	narrow_print(text, sizeof(text), "%S|%ls|%hs|%C", w("wide"), w("text"), "narrow", (int)'Q');
	CHECK(!strcmp(text, "wide|text|narrow|Q"));
	narrow_print(text, sizeof(text), "%p", (void *)0x1234abcd);
	CHECK(!strcmp(text, "1234ABCD"));
	narrow_print(text, sizeof(text), "%*d|%-*d|%.*f", 4, 7, 3, 8, 2, 1.0);
	CHECK(!strcmp(text, "   7|8  |1.00"));

	/* floats, Microsoft's way: 17 digits rounded half up, then rounded half
	   up again to the precision; zeros past the 17th digit */
	narrow_print(text, sizeof(text), "%.1f|%.2f|%.0f|%.0f|%.0f|%.2f|%.2f", 1.25, 0.125, 0.5, 2.5, 1.5, 0.995, -1.125);
	CHECK(!strcmp(text, "1.3|0.13|1|3|2|1.00|-1.13"));
	narrow_print(text, sizeof(text), "%.20f|%.0f", 0.1, 1152921504606846976.0);
	CHECK(!strcmp(text, "0.10000000000000001000|1152921504606847000"));
	narrow_print(text, sizeof(text), "%.2e|%.0e|%E|%.3e", 1.125, 2.5, 12345.678, from_bits(1));
	CHECK(!strcmp(text, "1.13e+000|3e+000|1.234568E+004|4.941e-324"));
	narrow_print(text, sizeof(text), "%g|%g|%g|%g|%#g|%g|%G", 0.0, 100000.0, 1000000.0, 0.0001234, 1.0, 1e-5, 2.5e-7);
	CHECK(!strcmp(text, "0|100000|1e+006|0.0001234|1.00000|1e-005|2.5E-007"));
	narrow_print(text, sizeof(text), "%+.1f|% .1f|%07.2f|%-7.2f|%#.0f|%5.3f", 1.25, 2.25, -1.125, 0.125, 3.0, 0.0625);
	CHECK(!strcmp(text, "+1.3| 2.3|-001.13|0.13   |3.|0.063"));
	{
		/* the largest double: its 17 digits, then zeros */
		static char long_text[400];
		int length = narrow_print(long_text, sizeof(long_text), "%f", 1.7976931348623157e308);
		CHECK(length == 316 && !strncmp(long_text, "179769313486231570000", 21) &&
		      !strcmp(long_text + 305, "0000.000000"));
	}

	/* a number wider than any the game prints keeps its digits, and a width
	   or a precision no int holds is only a large one */
	{
		static char wide_text[700];
		int volatile least = (int)0x80000000;
		int length = narrow_print(wide_text, sizeof(wide_text), "%600d|", 57);
		CHECK(length == 601 && wide_text[597] == ' ' && !strcmp(wide_text + 598, "57|"));
		length = narrow_print(wide_text, sizeof(wide_text), "%-600x|", 0x5a);
		CHECK(length == 601 && !strncmp(wide_text, "5a ", 3) && wide_text[600] == '|');
		length = narrow_print(wide_text, sizeof(wide_text), "%.600d|%+0520d", -57, 8);
		CHECK(length == -1 && !strncmp(wide_text, "-000", 4) && !strncmp(wide_text + 598, "057|+000", 8));
		length = narrow_print(wide_text, 8, "%99999999999d", 5);
		CHECK(length == -1 && !strncmp(wide_text, "        ", 8));
		length = narrow_print(wide_text, 8, "%*d", least, 5);
		CHECK(length == -1 && !strncmp(wide_text, "5       ", 8));
		length = narrow_print(wide_text, 8, "%.99999999999s|", "abc");
		CHECK(length == 4 && !strcmp(wide_text, "abc|"));
	}

	/* infinity and NaN, Microsoft's spelling: the letters are rounded as
	   digits when the precision cuts them */
	{
		double infinity = from_bits(0x7ff0000000000000ULL);
		double indefinite = from_bits(0xfff8000000000000ULL); /* 0/0 on x87 or SSE */
		double quiet = from_bits(0x7ff8000000000000ULL);
		narrow_print(text, sizeof(text), "%f|%f|%e|%g|%G", infinity, -infinity, infinity, infinity, -infinity);
		CHECK(!strcmp(text, "1.#INF00|-1.#INF00|1.#INF00e+000|1.#INF|-1.#INF"));
		narrow_print(text, sizeof(text), "%.2f|%5.3f|%.1f|%.0f|%9.3f|%-7.1f|", infinity, infinity, infinity, infinity, -infinity, infinity);
		CHECK(!strcmp(text, "1.#J|1.#IO|1.$|1|   -1.#IO|1.$    |"));
		narrow_print(text, sizeof(text), "%f|%f|%g|%5.3f|%.2f", quiet, indefinite, indefinite, quiet, indefinite);
		CHECK(!strcmp(text, "1.#QNAN0|-1.#IND00|-1.#IND|1.#QO|-1.#J"));
		wide_print(wide, 64, w("%.1f|%f"), infinity, indefinite);
		CHECK(same_wide(wide, "1.$|-1.#IND00"));
	}

	/* _vsnwprintf: the forms the game uses */
	wide_print(wide, 64, w("%d"), 1234);
	CHECK(same_wide(wide, "1234"));
	wide_print(wide, 64, w("%s/%s"), w("prefix"), w("name"));
	CHECK(same_wide(wide, "prefix/name"));
	wide_print(wide, 64, w("%hs"), "gamertag");
	CHECK(same_wide(wide, "gamertag"));
	wide_print(wide, 64, w("%S"), "");
	CHECK(same_wide(wide, ""));
	wide_print(wide, 64, w("Halo%04d|%d:%02d| %d%%|%c|%.1f"), 7, 3, 5, 50, (int)'x', 1.25);
	CHECK(same_wide(wide, "Halo0007|3:05| 50%|x|1.3"));
	wide[3] = 0x2222;
	result = wide_print(wide, 3, w("%s"), w("abc"));
	CHECK(result == 3 && wide[2] == 'c' && wide[3] == 0x2222);
	result = wide_print(wide, 3, w("%s"), w("abcd"));
	CHECK(result == -1 && wide[2] == 'c' && wide[3] == 0x2222);
	{
		wchar_t one[2] = {0x263a, 0};
		wide_print(wide, 64, w("[%s]"), one);
		CHECK(wide[0] == '[' && wide[1] == 0x263a && wide[2] == ']' && wide[3] == 0);
	}

	/* the wide string calls, through the compat declarations */
	CHECK(wcslen(w("sixteen")) == 7);
	{
		wchar_t buffer[8];
		for (int i = 0; i < 8; i++)
			buffer[i] = 0x1111;
		wcsncpy(buffer, w("ab"), 5);
		CHECK(buffer[0] == 'a' && buffer[1] == 'b' && buffer[2] == 0 && buffer[4] == 0 && buffer[5] == 0x1111);
		wcsncat(buffer, w("cdef"), 2);
		CHECK(same_wide(buffer, "abcd"));
		CHECK(wcschr(buffer, (wchar_t)'c') == buffer + 2 && !wcschr(buffer, (wchar_t)'z'));
		CHECK(wcschr(buffer, 0) == buffer + 4);
	}
	CHECK(!wcscmp(w("same"), w("same")) && wcscmp(w("a"), w("b")) < 0 && wcscmp(w("b"), w("a")) > 0);
	CHECK(!wcsncmp(w("prefix1"), w("prefix2"), 6) && wcsncmp(w("prefix1"), w("prefix2"), 7) < 0);
	CHECK(towlower('Q') == 'q' && towlower('q') == 'q' && towlower(0x263a) == 0x263a);
	CHECK(iswspace(' ') && iswspace('\t') && !iswspace('x'));
	CHECK(iswalnum('a') && iswalnum('Z') && iswalnum('5') && !iswalnum('-'));
	/* the accented letters of the game's virtual keyboard are letters; the
	   signs that lie among them are not */
	CHECK(iswalnum(0xe9) && iswalnum(0xc9) && iswalnum(0xdf) && iswalnum(0xff) && iswalnum(0x153));
	CHECK(!iswalnum(0xd7) && !iswalnum(0xf7) && !iswalnum(0xbf) && !iswalnum(0xa1));
	CHECK(towlower(0xc9) == 0xc9 && towlower(0x5b) == 0x5b);
	CHECK(!_wcsicmp(w("Profile"), w("pROFILE")) && _wcsicmp(w("a"), w("B")) < 0);
	CHECK(!_strnicmp("HELLOx", "helloY", 5) && _strnicmp("abc", "ABD", 3) < 0);

	/* x87 control: the game's two calls */
	unsigned int saved = _control87(0, 0);
	result = (int)_control87(0x9001f, 0x8001f);
	CHECK((result & 0x8001f) == 0x8001f);
	result = (int)_control87(0x9001f, 0xfffff);
	CHECK(result == 0x9001f);
#if defined(__i386__)
	CHECK((x87_control_word() & 0x1f3f) == 0x023f);
	x87_divide_by_zero();
	CHECK(_clearfp() & 0x08);
	CHECK(_clearfp() == 0);
#endif
	_control87(saved, 0xfffff);

	/* compiler support */
	CHECK(large_frame(3, 4) == 3011);
	CHECK(global_constructed == 1);
	{
		long *array = new long[3];
		constructed *object = new constructed;
		CHECK(array && object && object->value == 42);
		array[2] = 5;
		delete[] array;
		delete object;
	}
#if PORT_TEST_RUNTIME_HEAP
	/* the runtime's operator delete knows the blocks operator new handed
	   out, and no other address: not one inside a block, not a pool's or
	   the stack's, not a block already released */
	{
		static long pool[16];
		long on_stack = 0;
		long *array = new long[3];
		constructed *object = new constructed;
		void *array_address = array, *object_address = object;
		CHECK(port_operator_new_owns(array) && port_operator_new_owns(object));
		CHECK(!port_operator_new_owns(array + 1) && !port_operator_new_owns(pool + 4) &&
		      !port_operator_new_owns(&on_stack) && !port_operator_new_owns(0));
		delete[] array;
		delete object;
		CHECK(!port_operator_new_owns(array_address) && !port_operator_new_owns(object_address));
		/* a null pointer is released without a word */
		operator delete((void *)0);
		operator delete[]((void *)0);
		/* many blocks, so the runtime's table grows, released in another
		   order than they were made */
		static constructed *many[5000];
		long owned = 0, gone = 0, kept = 0;
		for (long i = 0; i < 5000; i++) {
			many[i] = new constructed;
			if (!many[i])
				break;
		}
		for (long i = 0; i < 5000; i++)
			owned += port_operator_new_owns(many[i]);
		for (long i = 0; i < 5000; i += 2)
			delete many[i];
		for (long i = 0; i < 5000; i++)
			if (i % 2)
				kept += port_operator_new_owns(many[i]);
			else
				gone += !port_operator_new_owns(many[i]);
		CHECK(owned == 5000 && gone == 2500 && kept == 2500);
		for (long i = 4999; i > 0; i -= 2)
			delete many[i];
		owned = 0;
		for (long i = 0; i < 5000; i++)
			owned += port_operator_new_owns(many[i]);
		CHECK(owned == 0);
		/* a block that goes back to the C library past operator delete
		   stays noted; handed out again it is counted once, not once a
		   time (the table grew by such a count without end) */
		{
			size_t before = port_operator_new_blocks(), kinds = 0;
			for (long i = 0; i < 2000; i++) {
				long k = 0;
				many[i] = new constructed;
				while (k < i && many[k] != many[i])
					k++;
				kinds += k == i;
				free(many[i]);
			}
			CHECK(port_operator_new_blocks() - before == kinds);
		}
	}
#endif
#if !defined(__ELF__)
	/* exp2, which clang calls for a power of two and the older Windows C
	   library lacks */
	{
		volatile double whole = 10.0, below = -1.0, part = 0.3, large = 1024.0, two = 2.0;
		CHECK(exp2(whole) == 1024.0 && exp2(below) == 0.5 && exp2(part) == pow(two, part));
		CHECK(exp2(large) > 1.7e308 && exp2(-large * 2) == 0.0);
	}
#endif
	/* a float converted to an integer, at the ends where the console's two
	   ways and this compiler's agree: toward zero, minus zero 0, and the low
	   bits of a value the type cannot hold but 32 bits can (past those they
	   differ: HALO2_PORT_TYPE_CHECKS=float reports the places) */
	{
		volatile float zero = -0.0f, less = -1.75f, least = -2147483648.0f, most = 2147483520.0f;
		volatile float most_unsigned = 4294967040.0f, byte_over = 300.0f, word_over = -70000.0f;
		volatile double last = 2147483647.75, first = -2147483648.75, last_unsigned = 4294967295.5;
		CHECK((long)zero == 0 && (long)less == -1 && (long)-less == 1);
		CHECK((unsigned long)(long)least == 0x80000000 && (long)most == 0x7fffff80);
		CHECK((long)last == 0x7fffffff && (unsigned long)(long)first == 0x80000000);
		CHECK((unsigned long)most_unsigned == 0xffffff00 && (unsigned long)last_unsigned == 0xffffffff);
		CHECK((unsigned long)less == 0xffffffff);
		CHECK((unsigned char)byte_over == 44 && (short)word_over == -4464 && (unsigned short)word_over == 0xee90);
	}
	/* 64-bit division and remainder, which clang's code for the msvc
	   targets leaves to _alldiv, _aulldiv, _allrem and _aullrem; volatile
	   so that no compiler works the results out itself */
	{
		volatile __int64 negative = -7000000000LL, big = 0x123456789ABCDEF0LL;
		volatile __int64 three = 3, minus_three = -3, two = 2, minus_nine = -9;
		volatile __int64 wide_divisor = 0x100000001LL;
		volatile unsigned __int64 all_ones = ~0ULL, ten = 10, unsigned_big = 0x123456789ABCDEF0ULL;
		volatile unsigned __int64 unsigned_wide_divisor = 0x100000001ULL;
		CHECK(negative / three == -2333333333LL);   /* toward zero */
		CHECK(-negative / minus_three == -2333333333LL);
		CHECK(minus_nine / two == -4);
		CHECK(big / wide_divisor == 0x12345678LL);
		CHECK(all_ones / ten == 1844674407370955161ULL);
		CHECK(unsigned_big / unsigned_wide_divisor == 0x12345678ULL);
		int right = 0;
		for (long divisor = 1; divisor <= 100; divisor++) {
			volatile __int64 d = divisor;
			volatile unsigned __int64 ud = (unsigned __int64)divisor;
			__int64 q = big / d;
			unsigned __int64 uq = all_ones / ud;
			if (q * divisor <= big && big - q * divisor < divisor &&
			    uq * divisor <= all_ones && all_ones - uq * divisor < (unsigned __int64)divisor)
				right++;
		}
		CHECK(right == 100);
		/* the remainder has the dividend's sign, and quotient times divisor
		   plus remainder gives the dividend back */
		volatile __int64 seven = 7, minus_seven = -7;
		CHECK(minus_seven % three == -1 && seven % minus_three == 1);
		CHECK(minus_seven % minus_three == -1 && seven % three == 1);
		CHECK(negative % three == -1 && big % wide_divisor == big - 0x12345678LL * 0x100000001LL);
		CHECK(all_ones % ten == 5 && unsigned_big % unsigned_wide_divisor ==
		      unsigned_big - 0x12345678ULL * 0x100000001ULL);
		int whole = 0;
		for (long divisor = -50; divisor <= 50; divisor++) {
			if (!divisor)
				continue;
			volatile __int64 d = divisor;
			volatile unsigned __int64 ud = (unsigned __int64)(divisor < 0 ? -divisor : divisor);
			__int64 r = negative % d, q = negative / d;
			unsigned __int64 ur = unsigned_big % ud, uq = unsigned_big / ud;
			if (q * divisor + r == negative && r <= 0 && -r < (divisor < 0 ? -divisor : divisor) &&
			    uq * ud + ur == unsigned_big && ur < ud)
				whole++;
		}
		CHECK(whole == 100);
	}
#if defined(__ELF__) && defined(__i386__)
	/* each helper called with its arguments 4 bytes past a 16-byte
	   boundary, as the game's 4-byte-aligned stack may leave them */
	{
		unsigned long at[4] = {0, 0, 0, 0};
		long long quotient = (long long)skewed_call((void *)helper_alldiv,
		                                            (unsigned long long)-7000000000LL, 3, &at[0]);
		unsigned long long unsigned_quotient = skewed_call((void *)helper_aulldiv, ~0ULL, 10, &at[1]);
		long long remainder = (long long)skewed_call((void *)helper_allrem, (unsigned long long)-7LL, 3, &at[2]);
		unsigned long long unsigned_remainder = skewed_call((void *)helper_aullrem, ~0ULL, 10, &at[3]);
		CHECK(quotient == -2333333333LL && unsigned_quotient == 1844674407370955161ULL);
		CHECK(remainder == -1 && unsigned_remainder == 5);
		CHECK(at[0] % 16 == 4 && at[1] % 16 == 4 && at[2] % 16 == 4 && at[3] % 16 == 4);
		/* the one quotient 64 bits cannot hold wraps to itself, and its
		   remainder is 0: no divide error */
		quotient = (long long)skewed_call((void *)helper_alldiv, 0x8000000000000000ULL, ~0ULL, &at[0]);
		remainder = (long long)skewed_call((void *)helper_allrem, 0x8000000000000000ULL, ~0ULL, &at[2]);
		CHECK((unsigned long long)quotient == 0x8000000000000000ULL && remainder == 0);
	}
#endif

	/* the standard calls, __cdecl under any default */
	{
		long values[5] = {5, -3, 9, 0, 2};
		qsort(values, 5, sizeof(long), compare_longs);
		CHECK(values[0] == -3 && values[1] == 0 && values[2] == 2 && values[3] == 5 && values[4] == 9);
	}
	sort_checks();
	CHECK(strlen("four") == 4 && !memcmp("abc", "abd", 2));
	CHECK(abs(-5) == 5 && abs(-7L) == 7L && abs(-2.5f) == 2.5f);
	CHECK(sqrt(16.0) == 4.0 && sqrt(2.25f) == 1.5f && floor(-1.5) == -2.0);
	CHECK(fabs(atan2(1.0, 1.0) - 0.7853981633974483) < 1e-12);
	/* the calls that are the processor's instructions on an x86 (math.h), against the functions' own values */
	CHECK(fabs(sin(1.0) - 0.8414709848078965) < 3e-16 && fabs(cos(1.0) - 0.5403023058681398) < 3e-16);
	CHECK(fabs(tan(1.0) - 1.5574077246549023) < 5e-16 && fabs(atan(2.0) - 1.1071487177940904) < 5e-16);
	CHECK(fabs(log(10.0) - 2.302585092994046) < 1e-15 && fabs(log10(1000.0) - 3.0) < 1e-15 && log(1.0) == 0.0);
	CHECK(fabs(asin(0.5) - 0.5235987755982989) < 3e-16 && fabs(acos(0.5) - 1.0471975511965979) < 5e-16);
	{
		/* (stored, since the float unit has more digits than a double) */
		double volatile ends[7] = {asin(1.0), asin(-1.0), asin(0.0), acos(1.0), acos(-1.0), acos(0.0), atan2(-0.0, -1.0)};
		CHECK(ends[0] == 1.5707963267948966 && ends[1] == -1.5707963267948966 && ends[2] == 0.0);
		CHECK(ends[3] == 0.0 && ends[4] == 3.141592653589793 && ends[5] == 1.5707963267948966 && ends[6] == -3.141592653589793);
	}
	CHECK(fabs(atan2(1.0, -1.0) - 2.356194490192345) < 1e-15 && fabs(atan2(-1.0, -1.0) + 2.356194490192345) < 1e-15);
	CHECK(atan2(0.0, 1.0) == 0.0 && atan2(1.0, 0.0) > 1.57 && atan2(-1.0, 0.0) < -1.57);
	{
		double beyond = acos(1.5), below = log(-1.0);	/* no number, as a library's */
		CHECK(beyond != beyond && below != below);
	}
#if defined(__i386__)
	/* The instruction knows pi to 66 bits, a library to many more: next to a half of pi they say 6.12303e-17 and
	   6.12323e-17. The console's cosine is the instruction. */
	{
		volatile double half = 1.5707963267948966;
		CHECK(fabs(cos(half) / 6.123031769111886e-17 - 1.0) < 1e-12);
	}
#endif
	CHECK(time(0) > 0);
	{
		/* seconds since 1970 in 32 bits, as on the console; the game takes
		   differences and seeds from it */
		time_t now = 0;
		time_t result = time(&now);
		CHECK(sizeof(time_t) == 4 && result == now && result > 0x40000000L);
	}

	/* the host calls that differ from Microsoft's for the game */
	{
		/* rand: Microsoft's sequence from the unseeded state, and its range */
		static const int first[10] = {41, 18467, 6334, 26500, 19169, 15724, 11478, 29358, 26962, 24464};
		int same = 1, in_range = 1, last = 0;
		for (int i = 0; i < 100000; i++) {
			last = rand();
			if (i < 10 && last != first[i])
				same = 0;
			if (last < 0 || last > 0x7fff)
				in_range = 0;
		}
		CHECK(same);
		CHECK(in_range && last == 1629);
	}
	{
		/* memcpy of a constant size: the compiler's forward copy, which
		   visible_geometry_reset relies on to clear an array from its first entry */
		struct entry { long a, b, c; } entries[8];
		for (int i = 0; i < 8; i++)
			entries[i].a = entries[i].b = entries[i].c = i + 1;
		entries[0].a = entries[0].b = entries[0].c = 0;
		memcpy(entries + 1, entries, sizeof(entries) - sizeof(entries[0]));
		int cleared = 1;
		for (int i = 0; i < 8; i++)
			if (entries[i].a || entries[i].b || entries[i].c)
				cleared = 0;
		CHECK(cleared);
		/* dwords first, then bytes: 6 bytes two up are one dword and two
		   bytes, the bytes read after the dword is written */
		char bytes[9] = "abcdefgh";
		memcpy(bytes + 2, bytes, 6);
		CHECK(!strcmp(bytes, "ababcdcd"));
	}
	{
		/* memcpy of a size known only when it runs: the library's copy,
		   which moves overlapping text as memmove does, both ways (the
		   virtual keyboard's insert inside the text and its backspace) */
		wchar_t keyboard[16];
		memcpy(keyboard, w("abcdef"), 7 * sizeof(wchar_t));
		volatile long length = 7, cursor = 3;
		long size = (length - cursor) * (long)sizeof(wchar_t);
		memcpy(keyboard + cursor + 1, keyboard + cursor, size);
		keyboard[cursor] = 'X';
		CHECK(same_wide(keyboard, "abcXdef"));
		size = (length + 1 - (cursor + 1)) * (long)sizeof(wchar_t);
		memcpy(keyboard + cursor, keyboard + cursor + 1, size);
		CHECK(same_wide(keyboard, "abcdef"));
		char line[16] = "0123456789";
		size = length;
		memcpy(line + 2, line, size);
		CHECK(!strcmp(line, "0101234569"));
	}
	{
		/* strncpy is the host's: Microsoft documents the same rules (zeros
		   after a short source up to the count, no zero when the source
		   fills it), which the game's 39 files rely on */
		char out[8];
		memset(out, '#', sizeof(out));
		CHECK(strncpy(out, "ab", 5) == out && !memcmp(out, "ab\0\0\0###", 8));
		memset(out, '#', sizeof(out));
		strncpy(out, "abcdefgh", 4);
		CHECK(!memcmp(out, "abcd####", 8));
	}
	{
		long *block = (long *)calloc(4, sizeof(long));
		CHECK(block && block[3] == 0);
		constructed *object = new (block) constructed;
		CHECK(object->value == 42 && block[0] == 42);
		free(block);
	}
	{
		FILE *file = fopen("build/port/msvc_runtime_test.tmp", "wb");
		CHECK(file != 0);
		if (file) {
			CHECK(fwrite("data", 1, 4, file) == 4);
			fclose(file);
			file = fopen("build/port/msvc_runtime_test.tmp", "rb");
			CHECK(file && fseek(file, 1, 0) == 0 && ftell(file) == 1 && fread(text, 1, 3, file) == 3 &&
			      !strncmp(text, "ata", 3));
			if (file)
				fclose(file);
		}
	}

	{
		/* the launch file as the game reads it (src/game_loop.cpp): a console
		   path, opened in text mode, with CR LF line ends, which Microsoft's
		   library turns into LF and the host's keeps; fscanf's "\n" skips
		   the CR as white space and the game cuts the line at its first CR,
		   LF or tab, so the name read is the same */
		FILE *file = fopen("build/port/msvc_runtime_launch.tmp", "wb");
		CHECK(file != 0);
		if (file) {
			const char *lines = "first\r\nsecond\r\nscript_name\r\n";
			fwrite(lines, 1, strlen(lines), file);
			fclose(file);
			char name[256];
			int read = 0;
			file = fopen("d:\\msvc_runtime_launch.tmp", "r");
			CHECK(file != 0);
			if (file) {
				if (!fscanf(file, "%*s\n%*s\n") && fgets(name, 255, file)) {
					char *end = strpbrk(name, "\r\n\t");
					if (end)
						*end = 0;
					read = 1;
				}
				fclose(file);
			}
			CHECK(read && !strcmp(name, "script_name"));
		}
	}

	/* the game's binary file writer tests its FILE * before it closes it
	   by converting it to an unsigned long and comparing that with 0
	   (if ((unsigned long)file > 0 && owns_file), havok_stdio_writer.cpp). The
	   comparison is unsigned, so a pointer in the upper half of the address
	   space, where a 32-bit program's memory can be, still counts as set; a
	   signed one would leave such a file open. Every compiler reads the
	   form. The pointers are volatile so that the comparison is made when
	   the test runs. */
	{
		static FILE *volatile low = (FILE *)0x1000;
		static FILE *volatile high = (FILE *)0x90000000;
		static FILE *volatile none = 0;
		CHECK((unsigned long)low > 0);
		CHECK((unsigned long)high > 0);
		CHECK(!((unsigned long)none > 0));
	}

	/* __assume(0) reached: the listed cases run, any other value goes on
	   with the next statement (after the switch, or into the case that
	   follows the default), and the place is reported once. Any other
	   __assume does nothing and leaves its argument unevaluated. The
	   values are volatile so that the switches are not decided at compile
	   time. */
	{
		volatile int one = 1, two = 2, seven = 7, none = 0;
		int places = port_assume_places();
		CHECK(assume_after_cases(one) == 11 && assume_after_cases(two) == 12);
		CHECK(assume_before_case(one) == 21 && assume_before_case(two) == 22);
		CHECK(port_assume_places() == places);
		CHECK(assume_after_cases(seven) == 10);
		CHECK(port_assume_places() == places + 1);
		CHECK(assume_after_cases(none) == 10 && assume_after_cases(-1) == 10);
		CHECK(port_assume_places() == places + 1);
		CHECK(assume_before_case(seven) == 21);
		CHECK(port_assume_places() == places + 2);
		__assume(assume_touch() != 0);
		__assume(none != 0);
		CHECK(assume_calls == 0 && port_assume_places() == places + 2);
#if defined(__clang__)
		/* at a function's end the program goes on too, with some value */
		CHECK(assume_at_end(one) == 1 && assume_at_end(two) == 2);
		none = assume_at_end(seven);
		CHECK(port_assume_places() == places + 3);
#endif
		printf("__assume(0) places reached: %d\n", port_assume_places());
	}

#if defined(__clang__)
	/* the other three forms clang's optimiser takes for impossible */
	{
		null_this *volatile nobody = 0;
		long volatile most = 0x7fffffff;
		union { float number; long bits; } both;
		CHECK(nobody->get() == -1);
		CHECK(read_as_long(&both.number, &both.bits) == 0x40000000);
		CHECK(!sum_is_larger(most) && sum_is_larger(1));
	}
	{
		__m128 room[3];
		float *numbers = (float *)room + 1;
		for (int i = 0; i < 8; i++)
			numbers[i] = (float)i;
		CHECK(sizeof(__m128) == 16 && __alignof(__m128) == 16 && sum_of_vectors((__m128 const *)numbers) == 14.0f);
	}
#endif

	printf("%d of %d runtime checks pass\n", checks - failures, checks);
	return failures ? 1 : 0;
}
