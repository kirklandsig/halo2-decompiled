/* The tests in msvc_runtime_test.cpp for formatting and comparing 8-bit and 16-bit text.
   They call the runtime through the same declarations as the game. */

/* These two print through _vsnprintf and _vsnwprintf and return the result. The game's own wrappers
   for 16-bit text pass on their arguments in the same way (unicode_strings.cpp). */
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

/* Builds a double from its exact bits so the tests can pass the smallest positive
   subnormal, infinity and the different NaNs. */
static double from_bits(unsigned __int64 bits)
{
	double value;
	memcpy(&value, &bits, sizeof(value));
	return value;
}

/* Convert an ASCII string to 16-bit text without relying on the type of L"".
   The caller must supply at most 127 bytes before the terminating zero.
   Rotate through buffers so one call can use several strings.
   The eighth subsequent conversion reuses the returned buffer. */
static const wchar_t *wide_from_ascii(const char *text)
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

/* _vsnprintf terminates a short result, leaves an exact fit unterminated
   and returns -1 on truncation. The # bytes mark untouched space. */
static void test_print_count(void)
{
	char text[64];
	int result;

	memset(text, '#', sizeof(text));
	result = narrow_print(text, 10, "abc");
	CHECK(result == 3 && !strcmp(text, "abc"));
	memset(text, '#', sizeof(text));
	result = narrow_print(text, 4, "abcd");
	CHECK(result == 4 && !strncmp(text, "abcd", 4) && text[4] == '#');
	memset(text, '#', sizeof(text));
	result = narrow_print(text, 4, "abcdef");
	CHECK(result == -1 && !strncmp(text, "abcd", 4) && text[4] == '#');
}

static void test_print_conversions(void)
{
	char text[64];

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
	narrow_print(text, sizeof(text), "%S|%ls|%hs|%C", wide_from_ascii("wide"), wide_from_ascii("text"), "narrow", (int)'Q');
	CHECK(!strcmp(text, "wide|text|narrow|Q"));
	narrow_print(text, sizeof(text), "%p", (void *)0x1234abcd);
	CHECK(!strcmp(text, "1234ABCD"));
	narrow_print(text, sizeof(text), "%*d|%-*d|%.*f", 4, 7, 3, 8, 2, 1.0);
	CHECK(!strcmp(text, "   7|8  |1.00"));
}

/* floats, Microsoft's way: 17 digits rounded half up, then rounded half
   up again to the precision; zeros past the 17th digit */
static void test_print_floats(void)
{
	char text[64];

	narrow_print(text, sizeof(text), "%.1f|%.2f|%.0f|%.0f|%.0f|%.2f|%.2f", 1.25, 0.125, 0.5, 2.5, 1.5, 0.995, -1.125);
	CHECK(!strcmp(text, "1.3|0.13|1|3|2|1.00|-1.13"));
	narrow_print(text, sizeof(text), "%.20f|%.0f", 0.1, 1152921504606846976.0);
	CHECK(!strcmp(text, "0.10000000000000001000|1152921504606847000"));
	narrow_print(text, sizeof(text), "%.2e|%.0e|%E|%.3e", 1.125, 2.5, 12345.678, from_bits(1));
	CHECK(!strcmp(text, "1.13e+000|3e+000|1.234568E+004|4.941e-324"));
	narrow_print(text, sizeof(text), "%.0e|%.2E|%.0e", 0.0, -0.0, 9.5);
	CHECK(!strcmp(text, "0e+000|-0.00E+000|1e+001"));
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
}

/* Checks that padding preserves the digits and that excessive widths and precisions
   give the expected output, even with the most negative int as a width. */
static void test_print_widths(void)
{
	static char padded_text[700];
	int volatile least = (int)0x80000000;
	int length = narrow_print(padded_text, sizeof(padded_text), "%600d|", 57);
	CHECK(length == 601 && padded_text[597] == ' ' && !strcmp(padded_text + 598, "57|"));
	length = narrow_print(padded_text, sizeof(padded_text), "%-600x|", 0x5a);
	CHECK(length == 601 && !strncmp(padded_text, "5a ", 3) && padded_text[600] == '|');
	length = narrow_print(padded_text, sizeof(padded_text), "%.600d|%+0520d", -57, 8);
	CHECK(length == -1 && !strncmp(padded_text, "-000", 4) && !strncmp(padded_text + 598, "057|+000", 8));
	length = narrow_print(padded_text, 8, "%99999999999d", 5);
	CHECK(length == -1 && !strncmp(padded_text, "        ", 8));
	length = narrow_print(padded_text, 8, "%*d", least, 5);
	CHECK(length == -1 && !strncmp(padded_text, "5       ", 8));
	length = narrow_print(padded_text, 8, "%.99999999999s|", "abc");
	CHECK(length == 4 && !strcmp(padded_text, "abc|"));
}

/* infinity and NaN, Microsoft's spelling: the letters are rounded as
   digits when the precision cuts them */
static void test_print_no_numbers(void)
{
	char text[64];
	wchar_t wide[64];
	double infinity = from_bits(0x7ff0000000000000ULL);
	double indefinite = from_bits(0xfff8000000000000ULL); /* 0/0 on x87 or SSE */
	double quiet = from_bits(0x7ff8000000000000ULL);
	narrow_print(text, sizeof(text), "%f|%f|%e|%g|%G", infinity, -infinity, infinity, infinity, -infinity);
	CHECK(!strcmp(text, "1.#INF00|-1.#INF00|1.#INF00e+000|1.#INF|-1.#INF"));
	narrow_print(text, sizeof(text), "%.2f|%5.3f|%.1f|%.0f|%9.3f|%-7.1f|",
	             infinity, infinity, infinity, infinity, -infinity, infinity);
	CHECK(!strcmp(text, "1.#J|1.#IO|1.$|1|   -1.#IO|1.$    |"));
	narrow_print(text, sizeof(text), "%f|%f|%g|%5.3f|%.2f", quiet, indefinite, indefinite, quiet, indefinite);
	CHECK(!strcmp(text, "1.#QNAN0|-1.#IND00|-1.#IND|1.#QO|-1.#J"));
	wide_print(wide, 64, wide_from_ascii("%.1f|%f"), infinity, indefinite);
	CHECK(same_wide(wide, "1.$|-1.#IND00"));
}

/* _vsnwprintf: the forms the game uses */
static void test_wide_print(void)
{
	wchar_t wide[64];
	int result;

	wide_print(wide, 64, wide_from_ascii("%d"), 1234);
	CHECK(same_wide(wide, "1234"));
	wide_print(wide, 64, wide_from_ascii("%s/%s"), wide_from_ascii("prefix"), wide_from_ascii("name"));
	CHECK(same_wide(wide, "prefix/name"));
	wide_print(wide, 64, wide_from_ascii("%hs"), "gamertag");
	CHECK(same_wide(wide, "gamertag"));
	wide_print(wide, 64, wide_from_ascii("%S"), "");
	CHECK(same_wide(wide, ""));
	wide_print(wide, 64, wide_from_ascii("Halo%04d|%d:%02d| %d%%|%c|%.1f"), 7, 3, 5, 50, (int)'x', 1.25);
	CHECK(same_wide(wide, "Halo0007|3:05| 50%|x|1.3"));
	wide[3] = 0x2222;
	result = wide_print(wide, 3, wide_from_ascii("%s"), wide_from_ascii("abc"));
	CHECK(result == 3 && wide[2] == 'c' && wide[3] == 0x2222);
	result = wide_print(wide, 3, wide_from_ascii("%s"), wide_from_ascii("abcd"));
	CHECK(result == -1 && wide[2] == 'c' && wide[3] == 0x2222);
	{
		wchar_t one[2] = {0x263a, 0};
		wide_print(wide, 64, wide_from_ascii("[%s]"), one);
		CHECK(wide[0] == '[' && wide[1] == 0x263a && wide[2] == ']' && wide[3] == 0);
	}
}

/* the wide string calls, through the compat declarations */
static void test_wide_strings(void)
{
	CHECK(wcslen(wide_from_ascii("sixteen")) == 7);
	{
		wchar_t buffer[8];
		for (int i = 0; i < 8; i++)
			buffer[i] = 0x1111;
		wcsncpy(buffer, wide_from_ascii("ab"), 5);
		CHECK(buffer[0] == 'a' && buffer[1] == 'b' && buffer[2] == 0 && buffer[4] == 0 && buffer[5] == 0x1111);
		wcsncat(buffer, wide_from_ascii("cdef"), 2);
		CHECK(same_wide(buffer, "abcd"));
		CHECK(wcschr(buffer, (wchar_t)'c') == buffer + 2 && !wcschr(buffer, (wchar_t)'z'));
		CHECK(wcschr(buffer, 0) == buffer + 4);
	}
	CHECK(!wcscmp(wide_from_ascii("same"), wide_from_ascii("same")) &&
	      wcscmp(wide_from_ascii("a"), wide_from_ascii("b")) < 0 &&
	      wcscmp(wide_from_ascii("b"), wide_from_ascii("a")) > 0);
	CHECK(!wcsncmp(wide_from_ascii("prefix1"), wide_from_ascii("prefix2"), 6) &&
	      wcsncmp(wide_from_ascii("prefix1"), wide_from_ascii("prefix2"), 7) < 0);
}

/* one letter, and texts compared without regard to capitals */
static void test_letters(void)
{
	CHECK(towlower('Q') == 'q' && towlower('q') == 'q' && towlower(0x263a) == 0x263a);
	CHECK(iswspace(' ') && iswspace('\t') && !iswspace('x'));
	CHECK(iswalnum('a') && iswalnum('Z') && iswalnum('5') && !iswalnum('-'));
	/* iswalnum accepts the keyboard's accented letters and excludes
	   the multiplication and division signs. towlower folds only ASCII. */
	CHECK(iswalnum(0xe9) && iswalnum(0xc9) && iswalnum(0xdf) && iswalnum(0xff) && iswalnum(0x153));
	CHECK(!iswalnum(0xd7) && !iswalnum(0xf7) && !iswalnum(0xbf) && !iswalnum(0xa1));
	CHECK(towlower(0xc9) == 0xc9 && towlower(0x5b) == 0x5b);
	CHECK(!_wcsicmp(wide_from_ascii("Profile"), wide_from_ascii("pROFILE")) &&
	      _wcsicmp(wide_from_ascii("a"), wide_from_ascii("B")) < 0);
	CHECK(!_strnicmp("HELLOx", "helloY", 5) && _strnicmp("abc", "ABD", 3) < 0);
}
