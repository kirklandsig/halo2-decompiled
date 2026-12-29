/* port/runtime/windows/host_layer_test_c_library.h: part of the host layer's test
   (host_layer_test.c): the C library's calls: numbers, prints, strings, the
   clock's time, and what the system says of itself. */

static void test_math(void)
{
	TEST_CHECK("floorf", "rounds down", floorf(-g_halff) == -1.0f && floorf(g_twof + g_halff) == 2.0f);
	TEST_CHECK("fabsf", "drops the sign", fabsf(-g_twof) == 2.0f);
	{
		/* stored as floats before they are compared: an x87 register
		   holds more digits than a float */
		volatile float root = sqrtf(g_twof), nearest = (float)sqrt(2.0), four = sqrtf(g_twof * 8.0f);
		TEST_CHECK("sqrtf", "is the float nearest the root", root == nearest && four == 4.0f);
	}
	TEST_CHECK("lrintf", "rounds a tie to the even integer", lrintf(g_twof + g_halff) == 2 && lrintf(3.0f + g_halff) == 4 &&
		lrintf(-g_halff) == 0);
	TEST_CHECK("lrint", "rounds a tie to the even integer", lrint(g_two + g_half) == 2 && lrint(-g_two - g_half) == -2 &&
		lrint(g_two + 0.75) == 3);
	TEST_CHECK("exp2", "is 2 to the power", exp2(g_two * 5.0) == 1024.0 && exp2(-g_two / 2.0) == 0.5);
	TEST_CHECK("exp2f", "is 2 to the power", exp2f(g_twof * 5.0f) == 1024.0f && exp2f(-1.0f) == 0.5f);
	TEST_CHECK("log2f", "is the power of 2", log2f(g_twof * 4.0f) == 3.0f && log2f(g_halff) == -1.0f);
	TEST_CHECK("powf", "raises to a power", powf(g_twof, 10.0f) == 1024.0f &&
		fabsf(powf(g_twof, g_halff) - 1.41421356f) < 2e-7f);
	/* Write out 2 to test the Windows wrapper. Without it, an optimizing
	   compiler can replace pow with exp2, which msvcrt.dll lacks. */
	TEST_CHECK("powf", "raises a 2 that the compiler sees", powf(2.0f, g_twof * 5.0f) == 1024.0f);
	{
		/* within a float's last digit (the Windows forms go through
		   double); stored as floats first, as sqrtf's are */
		volatile float sixth = asinf(g_halff), less = asinf(-g_halff), quarter = asinf(-g_halff * g_twof),
			zero = asinf(g_zero), outside = asinf(g_twof);
		TEST_CHECK("asinf", "is the arc sine, an odd function",
			fabsf(sixth - 0.523598776f) <= 6e-8f && fabsf(quarter + 1.57079633f) <= 1.2e-7f && zero == 0.0f &&
			less == -sixth);
		TEST_CHECK("asinf", "is not a number outside -1 to 1", isnan(outside));
	}
	{
		volatile float thousand = log10f(g_twof * 500.0f), one = log10f(g_twof / 2.0f),
			tenth = log10f(g_halff / 5.0f), level = log10f(g_twof), nothing = log10f(g_zero);
		TEST_CHECK("log10f", "is the power of 10",
			fabsf(thousand - 3.0f) <= 2.4e-7f && one == 0.0f && fabsf(tenth + 1.0f) <= 1.2e-7f &&
			fabsf(level - 0.301029996f) <= 3e-8f);
		TEST_CHECK("log10f", "is minus infinity for 0", isinf(nothing) && nothing < 0.0f);
	}
	TEST_CHECK("fmin", "the smaller, and the number when the other is not one",
		fmin(g_two, g_half) == 0.5 && fmin(g_zero / g_zero, g_two) == 2.0 && fmin(g_two, g_zero / g_zero) == 2.0);
	TEST_CHECK("fmax", "the larger, and the number when the other is not one",
		fmax(g_two, g_half) == 2.0 && fmax(g_zero / g_zero, g_half) == 0.5 && fmax(g_half, g_zero / g_zero) == 0.5);
	TEST_CHECK("isfinite", "tells numbers from infinity and not-a-number",
		isfinite(g_two) && !isfinite(g_two / g_zero) && !isfinite(g_zero / g_zero) && !isfinite((double)INFINITY));
	TEST_CHECK("sin", "the C library's double functions", sin(g_zero) == 0.0 && cos(g_zero) == 1.0 && tan(g_zero) == 0.0 &&
		fabs(asin(g_two / 2.0) * 2.0 - 3.14159265358979) < 1e-12 && exp(g_zero) == 1.0 && pow(g_two, 10.0) == 1024.0 &&
		sqrt(g_two * 8.0) == 4.0 && fabs(-g_half) == 0.5);
}

static void test_standard_output(void)
{
	/* printf's own stream: the middle one of these three lines is made
	   with fputs, fprintf and fputc to stdout, and the three must come
	   out whole and in this order (test.py looks for them) */
	int put, printed, first_mark, second_mark;
	printf("STDOUT one: printf\n");
	put = fputs("STDOUT two: fputs, ", stdout);
	printed = fprintf(stdout, "fprintf %d, fputc", 2);
	first_mark = fputc('!', stdout);
	second_mark = fputc('\n', stdout);
	printf("STDOUT three: printf\n");
	TEST_CHECK("stdout", "fputs, fprintf and fputc to it give their results",
		put >= 0 && printed == 16 && first_mark == '!' && second_mark == '\n');
	TEST_CHECK("fflush", "empties the standard output", fflush(stdout) == 0);
}

static void test_standard_error(void)
{
	TEST_CHECK("fputs", "writes to the standard error",
		fputs("host_layer_test: a line for the standard error\n", stderr) >= 0);
	TEST_CHECK("fputc", "writes to the standard error and gives the character back",
		fputc('-', stderr) == '-' && fputc('\n', stderr) == '\n');
}

static void test_float_environment(void)
{
	fenv_t saved;
	unsigned short narrow = 0x007f, restored = 0; /* x87 control word: 24-bit results, all exceptions masked */
	fegetenv(&saved);
	__asm__ volatile("fldcw %0" : : "m"(narrow));
	fesetenv(&saved);
	__asm__ volatile("fnstcw %0" : "=m"(restored));
	TEST_CHECK("fesetenv", "puts back the environment fegetenv stored", restored != narrow);
}

static void test_strings(void)
{
	static const char block[] = "name\0value\0";
	char text[16] = "abcdefgh";
	char words[] = " ,one,, two, ", rest[] = "a,b", *next, *word;
	word = strtok_r(words, " ,", &next);
	TEST_CHECK("strtok_r", "skips leading and repeated separators", word && !strcmp(word, "one") &&
		(word = strtok_r(NULL, " ,", &next)) && !strcmp(word, "two") && !strtok_r(NULL, " ,", &next));
	word = strtok_r(rest, "", &next);
	TEST_CHECK("strtok_r", "with no separators the whole string is one word",
		word && !strcmp(word, "a,b") && !strtok_r(NULL, "", &next));
	memmove(text + 2, text, 6);
	TEST_CHECK("memmove", "copies overlapping bytes", memcmp(text, "ababcdef", 8) == 0);
	TEST_CHECK("strstr", "finds a part, or NULL", strstr("gamepad library", "pad") != NULL &&
		strcmp(strstr("gamepad library", "pad"), "pad library") == 0 && strstr("gamepad", "x") == NULL);
	TEST_CHECK("strtol", "reads a signed number", strtol("-42z", NULL, 10) == -42 && strtol("0x10", NULL, 0) == 16);
	TEST_CHECK("memchr", "finds the first byte of a value, the zero byte too, or NULL",
		memchr(block, 0, sizeof(block)) == block + 4 && memchr(block, 'v', sizeof(block)) == block + 5 &&
		memchr(block, 'x', sizeof(block)) == NULL && memchr(block, 'v', 4) == NULL);
}

static void test_environment(void)
{
	const char *const name = "PORT_HOST_LAYER_VARIABLE";
	TEST_CHECK("setenv", "sets a variable, and its value may have a sign of equality in it",
		setenv(name, "a = b", 1) == 0 && getenv(name) && !strcmp(getenv(name), "a = b"));
	TEST_CHECK("setenv", "leaves one that is there as it is, unless it may be changed",
		setenv(name, "two", 0) == 0 && !strcmp(getenv(name), "a = b") && setenv(name, "two", 1) == 0 && !strcmp(getenv(name), "two"));
	TEST_CHECK("unsetenv", "takes it away", unsetenv(name) == 0 && !getenv(name));
}

static void test_time(void)
{
	struct timespec now, until, after;
	time_t seconds = time(NULL);
	long long difference, elapsed_ms;
	clock_gettime(CLOCK_REALTIME, &now);
	difference = (long long)seconds - (long long)now.tv_sec;
	TEST_CHECK("time", "is the real-time clock's seconds", difference >= -2 && difference <= 2 && sizeof(time_t) == 8);
	until = wait_deadline(CLOCK_MONOTONIC);
	TEST_CHECK("clock_nanosleep", "returns 0", clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == 0);
	TEST_CHECK("clock_nanosleep", "sleeps until the time given", is_past(CLOCK_MONOTONIC, &until));
	clock_gettime(CLOCK_MONOTONIC, &now);
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
	clock_gettime(CLOCK_MONOTONIC, &after);
	/* Dividing the signed difference rounds a partial millisecond up when tv_nsec wraps. */
	elapsed_ms = (after.tv_sec - now.tv_sec) * 1000LL + (after.tv_nsec - now.tv_nsec) / 1000000;
	TEST_CHECK("clock_nanosleep", "returns at once for a time already past", elapsed_ms < 40);
}

/* C99's rule for a print into a buffer: the whole length back, the text cut to the buffer and ended */
static void test_prints(void)
{
	char small[8];
	static char wide[3001];
	TEST_CHECK("snprintf", "prints a text that fits",
		snprintf(small, sizeof(small), "%d-%s", 42, "ab") == 5 && strcmp(small, "42-ab") == 0);
	TEST_CHECK("snprintf", "a text one shorter than the buffer fits",
		snprintf(small, sizeof(small), "%s", "abcdefg") == 7 && strcmp(small, "abcdefg") == 0);
	TEST_CHECK("snprintf", "cuts a longer text, ends it and gives its whole length",
		snprintf(small, sizeof(small), "%s", "0123456789") == 10 && strcmp(small, "0123456") == 0);
	TEST_CHECK("snprintf", "with size 0 writes nothing and gives the length", snprintf(NULL, 0, "%05d", 7) == 5);
	memset(wide, 'w', sizeof(wide) - 1);
	TEST_CHECK("snprintf", "gives the whole length of a text of 3,000 characters",
		snprintf(small, sizeof(small), "%s!", wide) == 3001 && strcmp(small, "wwwwwww") == 0);
}

static void test_system_numbers(void)
{
	long page = sysconf(_SC_PAGESIZE), processors = sysconf(_SC_NPROCESSORS_ONLN), other;
	const char *count = getenv("NUMBER_OF_PROCESSORS");
	errno = 0;
	other = sysconf(12345);
	TEST_CHECK("sysconf", "the page is 4096 bytes", page == 4096);
	TEST_CHECK("sysconf", "the processors online: one at least, and not the page's 4096",
		processors >= 1 && processors < 4096);
	printf("NOTE sysconf: %ld processors online\n", processors);
	if (count && *count)
		TEST_CHECK("sysconf", "the processors as the system's environment counts them",
			processors == strtol(count, NULL, 10));
	TEST_CHECK("sysconf", "-1 with errno EINVAL for a name it does not know", other == -1 && errno == EINVAL);
}
