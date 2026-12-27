/* This file tests how game code calls native C on AArch64 and how it
   handles shifts, float conversions and unaligned memory access.
   It supplies the game side of the tests in arm64_test.py.
   It uses four-byte pointers and Microsoft's layout. The native C side
   in arm64_test.c checks the values that cross between them. */
#include "arm64_test.h"

extern "C" int printf(const char *format, ...);

static void keep(test_values *out, TEST_VALUES)
{
	out->narrow[0] = flag;
	out->narrow[1] = signed_byte;
	out->real4 = real4;
	out->narrow[2] = unsigned_byte;
	out->narrow[3] = signed_short;
	out->whole8 = whole8;
	out->narrow[4] = unsigned_short;
	out->real8 = real8;
	out->whole = whole;
	out->count = count;
	out->address = address;
	out->before_last = before_last;
	out->last = last;
}

SIDE int memcmp(const void *, const void *, unsigned);
SIDE int game_compare(const void *a, const void *b, unsigned long long count)
{
	return memcmp(a, b, (unsigned)count);
}

SIDE int game_pointer_and_record_sizes() { return pack_test_sizes(sizeof(void *), sizeof(test_record)); }
SIDE void game_take(test_values *out, TEST_VALUES)
{
	keep(out, flag, signed_byte, real4, unsigned_byte, signed_short, whole8, unsigned_short, real8, whole, count,
		address, before_last, last);
}

/* the same values the other way, straight and through a pointer that the C side gave */
SIDE void c_take(test_values *out, TEST_VALUES);
typedef void (*take_function)(test_values *out, TEST_VALUES);
SIDE void game_hand_on(test_values *out, take_function to, const test_values *v)
{
	(to ? to : c_take)(out, v->narrow[0] != 0, (signed char)v->narrow[1], v->real4, (unsigned char)v->narrow[2], (short)v->narrow[3],
		v->whole8, (unsigned short)v->narrow[4], v->real8, v->whole, v->count, v->address, v->before_last, v->last);
}
SIDE take_function game_take_address() { return game_take; }

/* narrow results of functions that set extra bits above the result */
SIDE bool c_dirty_bool(int value);
SIDE short c_dirty_short(int value);
SIDE unsigned char c_dirty_byte(int value);
SIDE int game_narrow_results(int value) { return c_dirty_bool(value) + 2 * (c_dirty_short(value) == (short)value) + 4 * c_dirty_byte(value); }
SIDE int game_index(const int *numbers, int index, bool twice) { return numbers[index] * (twice ? 2 : 1); }

/* records in the 4 GB: a list that the C side made, and one of the game's own */
SIDE int game_sum(const test_record *record)
{
	int sum = 0;
	for (; record; record = record->next)
		sum += record->key + record->text[0];
	return sum;
}
static test_record g_last = { 3, 0, "c" };
static test_record g_first = { 1, &g_last, "a" };
SIDE test_record *game_records() { return &g_first; }
SIDE int c_sum(const test_record *record);
SIDE int game_sum_of_own_stack()
{
	test_record second = { 20, &g_last, "x" }, first = { 10, &second, "y" };
	return c_sum(&first);
}

/* a float that comes back: a C++ function's as a double (console_floats.py), a C function's as it is */
float game_half(float value) { return value * 0.5f; }
SIDE float c_half(float value);
float game_half_and_one(float value) { return c_half(value) + 1; }

/* records by value: floats alone go in the float registers on both sides. Others are words to the game's code */
SIDE test_three game_three(test_three a, float by)
{
	test_three r = { a.x * by, a.y * by, a.z * by };
	return r;
}
SIDE int game_two(test_two a, int b) { return a.a * 100 + a.b * 10 + b; }
SIDE test_ten game_ten(int first)
{
	test_ten r;
	for (int i = 0; i < 10; i++)
		r.a[i] = first + i;
	return r;
}

/* Reads the extra arguments in the order given by kinds.
   'i' selects an int, 'd' a double and 'l' a long long.
   Other codes select the first character of a string.
   Each step multiplies the running total by three and adds the next value.
   The result is the total converted to int. */
SIDE int game_values(const char *kinds, ...)
{
	char *at;
	double sum = 0;
	__builtin_va_start(at, kinds);
	for (; *kinds; kinds++)
	{
		double value;
		switch (*kinds)
		{
		case 'i': value = __builtin_va_arg(at, int); break;
		case 'd': value = __builtin_va_arg(at, double); break;
		case 'l': value = (double)__builtin_va_arg(at, long long); break;
		default: value = *__builtin_va_arg(at, const char *); break;
		}
		sum = sum * 3 + value;
	}
	__builtin_va_end(at);
	return (int)sum;
}
SIDE int game_values_call() { return game_values("idlpid", 1, 2.0, 3LL, "A", 5, 6.0); }
SIDE int game_print(const char *text, const void *address) { return printf("%s %d %.3f %lld %p|\n", text, -7, 2.5, 1LL << 40, address); }

/* a class: its table of functions holds 4-byte addresses, and an object starts with the table's */
class c_test
{
public:
	c_test(int v) : value(v) {}
	virtual int get(int add) { return value + add; }
	virtual ~c_test() {}
	int value;
};
class c_test_more : public c_test
{
public:
	c_test_more(int v) : c_test(v * 2) {}
	virtual int get(int add) { return c_test::get(add) + 1; }
};
static c_test_more g_object(21); /* made before the test's main */
static int g_order = c_dirty_byte(200);
SIDE c_test *game_object() { return &g_object; }
SIDE int game_order() { return g_order; }

/* Tests the x86 results for shifts and float conversions that C++ leaves
   undefined, and reads and writes volatile values at odd addresses. */
SIDE int game_shift(int value, int count) { return (value << count) ^ (value >> count); }
SIDE int game_float_to_int(float value) { return (int)value; }
SIDE unsigned int game_float_to_unsigned(float value) { return (unsigned int)value; }
SIDE int game_odd_volatile(char *at)
{
	*(volatile int *)(at + 1) = 0x12345678;
	*(volatile short *)(at + 7) = 0x55;
	return *(volatile int *)(at + 1) + *(volatile short *)(at + 7);
}
