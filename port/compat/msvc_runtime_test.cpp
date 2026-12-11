/* port/compat/msvc_runtime_test.cpp: a check of the port's C runtime as the
   game reaches it. It is compiled like a game file (port/compat's headers,
   the game's compiler flags, the fastcall default where the compiler has
   one), linked with msvc_runtime.c and the host's C library, and run; it
   prints each failing check and exits non-zero if any fails. port/probe.py
   --runtime builds and runs it in each mode. Only names the game itself uses
   are called. */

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
	CHECK(same_wide(wide, "Halo0007|3:05| 50%|x|1.2") || same_wide(wide, "Halo0007|3:05| 50%|x|1.3"));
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

	printf("%d of %d runtime checks pass\n", checks - failures, checks);
	return failures ? 1 : 0;
}
