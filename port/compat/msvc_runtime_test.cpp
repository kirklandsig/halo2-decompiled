/* port/compat/msvc_runtime_test.cpp: a check of the port's C runtime as the
   game reaches it. It is compiled like a game file (port/compat's headers,
   the game's compiler flags, the fastcall default where the compiler has
   one), linked with msvc_runtime.c and the host's C library, and run; it
   prints each failing check and exits non-zero if any fails. port/probe.py
   --runtime builds and runs it in each mode, and with --target msvc as a
   Windows program, linked with a Windows C library (--wine runs it). Only
   names the game itself uses are called. */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <wchar.h>
#include <float.h>
#include <time.h>
#include <new>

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

int main()
{
	char text[64];
	wchar_t wide[64];
	int result;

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
	CHECK(!_wcsicmp(w("Profile"), w("pROFILE")) && _wcsicmp(w("a"), w("B")) < 0);
	CHECK(!_strnicmp("HELLOx", "helloY", 5) && _strnicmp("abc", "ABD", 3) < 0);

	/* x87 control: the game's two calls */
	unsigned int saved = _control87(0, 0);
	result = (int)_control87(0x9001f, 0x8001f);
	CHECK((result & 0x8001f) == 0x8001f);
	result = (int)_control87(0x9001f, 0xfffff);
	CHECK(result == 0x9001f);
	CHECK((x87_control_word() & 0x1f3f) == 0x023f);
	x87_divide_by_zero();
	CHECK(_clearfp() & 0x08);
	CHECK(_clearfp() == 0);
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

	/* the standard calls, __cdecl under any default */
	{
		long values[5] = {5, -3, 9, 0, 2};
		qsort(values, 5, sizeof(long), compare_longs);
		CHECK(values[0] == -3 && values[1] == 0 && values[2] == 2 && values[3] == 5 && values[4] == 9);
	}
	CHECK(strlen("four") == 4 && !memcmp("abc", "abd", 2));
	CHECK(abs(-5) == 5 && abs(-7L) == 7L && abs(-2.5f) == 2.5f);
	CHECK(sqrt(16.0) == 4.0 && sqrt(2.25f) == 1.5f && floor(-1.5) == -2.0);
	CHECK(fabs(atan2(1.0, 1.0) - 0.7853981633974483) < 1e-12);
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
		   function_2cb30 relies on to clear an array from its first entry */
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
	   (if ((unsigned long)file > 0 && owns_file), unknown_2d7aa0.cpp). The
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

	printf("%d of %d runtime checks pass\n", checks - failures, checks);
	return failures ? 1 : 0;
}
