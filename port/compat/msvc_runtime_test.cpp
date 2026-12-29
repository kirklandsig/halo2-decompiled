/* Test the port's C runtime from a caller compiled like the game.
   msvc_runtime_test.py builds this program and checks the output.
   Start at main for the choice of run and the list of ordinary tests.
   The ordinary run prints each failed check and returns a nonzero
   status if any fail. Text and sorting have separate test headers.

   PORT_RUNTIME_TEST selects one of four other runs. The Python driver
   checks the runtime's messages and the program's exit status.

   delete-pool-object   Stop on an attempt to delete an object in a pool.
   assume-stop          Stop at __assume(0) with HALO2_PORT_ASSUME_STOP=1.
   type-checks          Report invalid bools, calls through incompatible
                        function pointers and float conversions that give
                        different integers. Continue after each report.
   stack-check          Stop on a write past a local variable.

   At compile time type-checks needs HALO2_PORT_TYPE_CHECKS=1,float and stack-check needs HALO2_PORT_TYPE_CHECKS=stack.

   The test also declares getenv, a substitute for the platform's path
   mapping and functions that query the runtime's heap and report counts. */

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

#include "msvc_runtime_test_text.h"
#include "msvc_runtime_test_sort.h"

#if defined(__i386__) /* the x87 float unit, which the 32-bit program computes on */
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

/* Clang's msvc targets use the Microsoft names for new and delete,
   which the runtime defines. GCC and clang's linux target call the
   host C++ library's operators. Only test ownership in the first case. */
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

/* Test that operator delete refuses an object in a pool and stops the
   program. A return from operator delete means the test fails.
   The game owns its pool storage. This test uses static storage and
   calls delete to reproduce what happens when a class's destructor
   calls operator delete instead of returning the object to the pool.
   Print the address first so the driver can check it in the message. */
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

/* When the game reaches __assume(0), the port reports the location
   and continues with the next statement (msvc.h). Test both positions
   of the default label. The first switch ends there. The second falls
   through to case 1. */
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
/* Check that the port's compiler flags preserve four behaviors the game
   relies on. A function that returns a value can reach __assume(0) at
   its end. The game checks "this" for null, reads a value through a
   different type and adds signed integers that wrap around.
   CLANG_COMMON in port/probe.py controls the optimizations that affect
   these cases. Keep the functions out of line so the compiler cannot
   work out the answers from their callers. */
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

/* Check that the compiler can load and add vectors off a 16-byte
   boundary. With -fmax-type-align it must avoid instructions that
   fault on these addresses. */
__declspec(noinline) static float sum_of_vectors(__m128 const *vectors)
{
	__m128 sum = _mm_add_ps(vectors[0], vectors[1]);
	return sum.m128_f32[0] + sum.m128_f32[3];
}
#endif

/* In assume-stop mode, an __assume(0) reached with HALO2_PORT_ASSUME_STOP=1
   must not return */
static int reach_assume(void)
{
	volatile int value = 7;
	int result = assume_after_cases(value);
	printf("__assume(0) returned (%d)\n", result);
	return 1;
}

/* Each returns how many reports of its kind the runtime has made
   (runtime/checks.h). */
extern "C" int __cdecl port_bool_reports(void) PORT_RUNTIME(bool_reports);
extern "C" int __cdecl port_call_reports(void) PORT_RUNTIME(call_reports);
extern "C" int __cdecl port_cast_reports(void) PORT_RUNTIME(cast_reports);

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

/* Converts floating-point values to integers to test the runtime's cast reports.
   The runtime reports each location once if the low bits of the console's x87 result
   differ from the 32-bit conversion here. Overflow of a smaller type alone gets no report. */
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

/* In type-checks mode, cause reports of all three kinds and print their counts.
   Record each bool read as one decimal digit.
   The console treats 2 as true. Clang's low-bit test reads it as false.
   One read site sees 5 and then 4, which warrant separate reports.
   Also call two functions through a pointer with the wrong parameter type.
   Of the numbers converted to integers, only 3e9f and 1e30 give a report. */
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
	       read, sum, port_bool_reports(), port_call_reports(), port_cast_reports());
	return 0;
}

/* Test substitute for the path mapping used by the runtime's fopen.
   Map d:\ and D:\ to build/port/ and change backslashes to forward
   slashes in every path. The prefix must fit. Return -1 if the remaining path will not fit. */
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

/* Check that a write past a local structure trips the stack check.
   The structure takes 6 bytes. On the console its stack slots hold 8.
   The first call writes 4 bytes. The second writes 16 and overwrites
   the word the function checks before returning. */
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
	stack_check_short result = {};
	fill((long volatile *)&result, count);
	return result.value;
}

static int reach_stack_check(void)
{
	static int (*volatile frame)(int) = stack_check_frame;
	printf("stack check: inside %d\n", frame(1));
	fflush(0);
	printf("stack check: the function returned %d\n", frame(4));
	return 0;
}

#if defined(__ELF__) && defined(__i386__)
/* The game guarantees only 4-byte stack alignment. skewed_call places
   two 8-byte arguments 4 bytes past a 16-byte boundary, records their
   starting address in *stack and returns the division helper's result.
   The helper removes its arguments from the stack.
   An aligned SSE load of both arguments would fault here because this
   test has no SSE fix-up (see PORT_DIVISION_READ in msvc_runtime.c).
   The four declarations below supply only the helpers' addresses. */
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

/* the control word of the x87 unit: the game's two calls */
static void test_float_unit(void)
{
	const unsigned ms_exceptions = 0x8001f, ms_control_mask = 0xfffff;
	const unsigned ms_53_bits_masked = 0x10000 | ms_exceptions;
	unsigned saved = _control87(0, 0);
	unsigned result = _control87(ms_53_bits_masked, ms_exceptions);
	CHECK((result & ms_exceptions) == ms_exceptions);
	result = _control87(ms_53_bits_masked, ms_control_mask);
	CHECK(result == ms_53_bits_masked);
#if defined(__i386__)
	const unsigned x87_exceptions = 0x3f, x87_control_mask = 0x1f3f;
	const unsigned x87_53_bits_masked = 0x200 | x87_exceptions;
	const unsigned ms_divide_by_zero = 0x08;
	CHECK((x87_control_word() & x87_control_mask) == x87_53_bits_masked);
	x87_divide_by_zero();
	CHECK(_clearfp() & ms_divide_by_zero);
	CHECK(_clearfp() == 0);
#endif
	_control87(saved, ms_control_mask);
}

static void test_compiler_support(void)
{
	CHECK(large_frame(3, 4) == 3011);
	CHECK(global_constructed == 1);
	{
		long *array = new long[3];
		constructed *object = new constructed;
		CHECK(array && object && object->value == 42);
		if (array)
			array[2] = 5;
		delete[] array;
		delete object;
	}
}

#if PORT_TEST_RUNTIME_HEAP
/* the runtime's operator delete knows the blocks operator new handed
   out, and no other address: not one inside a block, not a pool's or
   the stack's, not a block already released by delete */
static void test_block_owners(void)
{
	static long pool[16];
	long on_stack = 0;
	long *array = new long[3];
	constructed *object = new constructed;
	void *array_address = array, *object_address = object;
	CHECK(port_operator_new_owns(array) && port_operator_new_owns(object));
	CHECK(array && !port_operator_new_owns(array + 1) && !port_operator_new_owns(pool + 4) &&
	      !port_operator_new_owns(&on_stack) && !port_operator_new_owns(0));
	delete[] array;
	delete object;
	CHECK(!port_operator_new_owns(array_address) && !port_operator_new_owns(object_address));
	/* a null pointer is released without a word */
	operator delete((void *)0);
	operator delete[]((void *)0);
}

#define MANY_BLOCKS 5000
static constructed *many[MANY_BLOCKS];

static long many_owned(void)
{
	long owned = 0;
	for (long i = 0; i < MANY_BLOCKS; i++)
		owned += port_operator_new_owns(many[i]);
	return owned;
}

/* many blocks, so the runtime's table grows, released in another
   order than they were made */
static void test_many_blocks(void)
{
	long gone = 0, kept = 0;
	for (long i = 0; i < MANY_BLOCKS; i++) {
		many[i] = new constructed;
		if (!many[i])
			break;
	}
	long owned = many_owned();
	for (long i = 0; i < MANY_BLOCKS; i += 2)
		delete many[i];
	for (long i = 0; i < MANY_BLOCKS; i++)
		if (i % 2)
			kept += port_operator_new_owns(many[i]);
		else
			gone += !port_operator_new_owns(many[i]);
	CHECK(owned == MANY_BLOCKS && gone == MANY_BLOCKS / 2 && kept == MANY_BLOCKS / 2);
	for (long i = MANY_BLOCKS - 1; i > 0; i -= 2)
		delete many[i];
	CHECK(many_owned() == 0);
}

/* Checks that the ownership table counts a reused address only once.
   A direct call to free leaves the address in the table, so counting
   it again each time new hands it out would grow the table without limit. */
static void test_blocks_freed_past_delete(void)
{
	size_t before = port_operator_new_blocks(), distinct_addresses = 0;
	for (long i = 0; i < 2000; i++) {
		long k = 0;
		many[i] = new constructed;
		if (!many[i]) {
			CHECK(many[i]);
			return;
		}
		while (k < i && many[k] != many[i])
			k++;
		distinct_addresses += k == i;
		free(many[i]);
	}
	CHECK(port_operator_new_blocks() - before == distinct_addresses);
}
#endif

#if !defined(__ELF__)
/* exp2, which the older Windows C library lacks and the runtime supplies */
static void test_exp2(void)
{
	volatile double whole = 10.0, below = -1.0, part = 0.3, large = 1024.0, two = 2.0;
	CHECK(exp2(whole) == 1024.0 && exp2(below) == 0.5 && exp2(part) == pow(two, part));
	CHECK(exp2(large) > 1.7e308 && exp2(-large * 2) == 0.0);
}
#endif

/* Check conversions to integers where both console methods and this
   compiler agree. They round toward zero and convert negative zero to 0.
   A smaller type keeps the low bits when the result fits in 32 bits.
   Beyond that range the methods can disagree. HALO2_PORT_TYPE_CHECKS=float
   reports where they give different results. */
static void test_float_to_integer(void)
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

/* 64-bit division and remainder, which clang's code for the x86 msvc
   targets leaves to _alldiv, _aulldiv, _allrem and _aullrem; volatile
   so that no compiler works the results out itself */
static volatile __int64 negative = -7000000000LL, big = 0x123456789ABCDEF0LL;
static volatile __int64 three = 3, minus_three = -3, two = 2, minus_nine = -9;
static volatile __int64 wide_divisor = 0x100000001LL;
static volatile unsigned __int64 all_ones = ~0ULL, ten = 10, unsigned_big = 0x123456789ABCDEF0ULL;
static volatile unsigned __int64 unsigned_wide_divisor = 0x100000001ULL;

static void test_quotients(void)
{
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
}

/* the remainder has the dividend's sign, and quotient times divisor
   plus remainder gives the dividend back */
static void test_remainders(void)
{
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
static void test_division_unaligned(void)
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
	/* the one quotient signed 64 bits cannot hold wraps to the least
	   signed value, and its remainder is 0: no divide error */
	quotient = (long long)skewed_call((void *)helper_alldiv, 0x8000000000000000ULL, ~0ULL, &at[0]);
	remainder = (long long)skewed_call((void *)helper_allrem, 0x8000000000000000ULL, ~0ULL, &at[2]);
	CHECK((unsigned long long)quotient == 0x8000000000000000ULL && remainder == 0);
}
#endif

/* Check the overloads in math.h and the precision of the console's instructions. */
static void test_mathematics(void)
{
	CHECK(abs(-5) == 5 && abs(-7L) == 7L && abs(-2.5f) == 2.5f);
	CHECK(sqrt(16.0) == 4.0 && sqrt(2.25f) == 1.5f && floor(-1.5) == -2.0);
	CHECK(fabs(atan2(1.0, 1.0) - 0.7853981633974483) < 1e-12);
	/* the calls that are the processor's instructions on an x86 (math.h), against the functions' own values */
	CHECK(fabs(sin(1.0) - 0.8414709848078965) < 3e-16 && fabs(cos(1.0) - 0.5403023058681398) < 3e-16);
	CHECK(fabs(tan(1.0) - 1.5574077246549023) < 5e-16 && fabs(atan(2.0) - 1.1071487177940904) < 5e-16);
	CHECK(fabs(log(10.0) - 2.302585092994046) < 1e-15 && fabs(log10(1000.0) - 3.0) < 1e-15 && log(1.0) == 0.0);
	CHECK(fabs(asin(0.5) - 0.5235987755982989) < 3e-16 && fabs(acos(0.5) - 1.0471975511965979) < 5e-16);
	{
		/* Store the results to round them to double precision before comparing. */
		double volatile ends[7] = {asin(1.0), asin(-1.0), asin(0.0),
		                           acos(1.0), acos(-1.0), acos(0.0), atan2(-0.0, -1.0)};
		CHECK(ends[0] == 1.5707963267948966 && ends[1] == -1.5707963267948966 && ends[2] == 0.0);
		CHECK(ends[3] == 0.0 && ends[4] == 3.141592653589793 &&
		      ends[5] == 1.5707963267948966 && ends[6] == -3.141592653589793);
	}
	CHECK(fabs(atan2(1.0, -1.0) - 2.356194490192345) < 1e-15 && fabs(atan2(-1.0, -1.0) + 2.356194490192345) < 1e-15);
	CHECK(atan2(0.0, 1.0) == 0.0 && atan2(1.0, 0.0) > 1.57 && atan2(-1.0, 0.0) < -1.57);
	{
		double beyond = acos(1.5), below = log(-1.0);	/* NaN, as a library's */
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
}

/* Check that time_t holds 32 bits as on the console and that the clock
   reads later than January 10, 2004 at 13:37:04 UTC.
   The game uses seconds since 1970 to measure intervals and seed
   random numbers. */
static void test_time(void)
{
	const time_t time_cutoff = 0x40000000L;
	time_t now = time(0);
	CHECK(sizeof(time_t) == 4 && now > time_cutoff);
}

/* rand: the first ten numbers of Microsoft's sequence from the unseeded
   state, its 100,000th number, which is 1629, and its range */
static void test_rand(void)
{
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

/* Check that memcpy with a constant size copies forward in four-byte
   words and then in bytes. The macro in string.h selects port_memcpy_forward.
   visible_geometry_reset relies on this order to clear an array from
   its first entry. */
static void test_memcpy_forward(void)
{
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

/* memcpy of a size known only when it runs: the library's copy,
   which moves overlapping text as memmove does, both ways (the
   virtual keyboard's insert inside the text and its backspace) */
static void test_memcpy_overlap(void)
{
	wchar_t keyboard[16];
	memcpy(keyboard, wide_from_ascii("abcdef"), 7 * sizeof(wchar_t));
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

/* Check string length and a comparison that stops before the first differing byte. */
static void test_strlen_and_memcmp(void)
{
	CHECK(strlen("four") == 4 && !memcmp("abc", "abd", 2));
}

/* strncpy is the host's: Microsoft documents the same rules (zeros
   after a short source up to the count, no zero when the source
   fills it), which 44 game files rely on */
static void test_strncpy(void)
{
	char out[8];
	memset(out, '#', sizeof(out));
	CHECK(strncpy(out, "ab", 5) == out && !memcmp(out, "ab\0\0\0###", 8));
	memset(out, '#', sizeof(out));
	strncpy(out, "abcdefgh", 4);
	CHECK(!memcmp(out, "abcd####", 8));
}

static void test_placement_new(void)
{
	long *block = (long *)calloc(4, sizeof(long));
	CHECK(block && block[3] == 0);
	if (!block)
		return;
	constructed *object = new (block) constructed;
	CHECK(object->value == 42 && block[0] == 42);
	free(block);
}

static void test_files(void)
{
	char text[64];
	FILE *file = fopen("build/port/msvc_runtime_test.tmp", "wb");
	CHECK(file != 0);
	if (file) {
		CHECK(fwrite("data", 1, 4, file) == 4);
		CHECK(fclose(file) == 0);
		file = fopen("build/port/msvc_runtime_test.tmp", "rb");
		CHECK(file && fseek(file, 1, 0) == 0 && ftell(file) == 1 && fread(text, 1, 3, file) == 3 &&
		      !strncmp(text, "ata", 3));
		if (file)
			CHECK(fclose(file) == 0);
	}
}

/* the launch file as the game reads it (src/main/game_loop.cpp): a console
   path, opened in text mode, with CR LF line ends, which Microsoft's
   library turns into LF and Linux's keeps; fscanf's "\n" skips
   the CR as white space and the game cuts the line at its first CR,
   LF or tab, so the name read is the same */
static void test_launch_file(void)
{
	FILE *file = fopen("build/port/msvc_runtime_launch.tmp", "wb");
	CHECK(file != 0);
	if (file) {
		const char *lines = "first\r\nsecond\r\nscript_name\r\n";
		CHECK(fwrite(lines, 1, strlen(lines), file) == strlen(lines));
		CHECK(fclose(file) == 0);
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
			CHECK(fclose(file) == 0);
		}
		CHECK(read && !strcmp(name, "script_name"));
	}
}

/* Checks that a FILE * in the upper half of the address space, where a
   32-bit program's memory can be, counts as set. The game's binary file
   writer tests its FILE * before it closes it by converting it to an
   unsigned long and comparing that with 0
   (if ((unsigned long)file > 0 && owns_file), physlib_stdio_writer.cpp).
   A signed comparison would leave such a file open. Every compiler reads
   the form. The pointers are volatile so that the comparison is made when
   the test runs. */
static void test_file_pointer(void)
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
   follows the default), and the place is reported once. In ordinary
   builds __assume leaves nonconstant arguments unevaluated. The
   values are volatile so that the switches are not decided at compile
   time. */
static void test_assume(void)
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
/* Check a null this pointer, access through different types, signed
   overflow and a vector load off a 16-byte boundary. */
static void test_optimiser_forms(void)
{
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
}
#endif

int main()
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

	test_print_count();
	test_print_conversions();
	test_print_floats();
	test_print_widths();
	test_print_no_numbers();
	test_wide_print();
	test_wide_strings();
	test_letters();
	test_float_unit();
	test_compiler_support();
#if PORT_TEST_RUNTIME_HEAP
	test_block_owners();
	test_many_blocks();
	test_blocks_freed_past_delete();
#endif
#if !defined(__ELF__)
	test_exp2();
#endif
	test_float_to_integer();
	test_quotients();
	test_remainders();
#if defined(__ELF__) && defined(__i386__)
	test_division_unaligned();
#endif
	test_sort();
	test_strlen_and_memcmp();
	test_mathematics();
	test_time();
	test_rand();
	test_memcpy_forward();
	test_memcpy_overlap();
	test_strncpy();
	test_placement_new();
	test_files();
	test_launch_file();
	test_file_pointer();
	test_assume();
#if defined(__clang__)
	test_optimiser_forms();
#endif

	printf("%d of %d runtime checks pass\n", checks - failures, checks);
	return failures ? 1 : 0;
}
