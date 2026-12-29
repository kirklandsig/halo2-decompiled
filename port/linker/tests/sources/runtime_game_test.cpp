/* This file tests the C library functions in port/link/game_runtime.c through the
   headers the game uses in port/compat. It is the game's side of check_runtime
   in ../linux_names.py.

   Start with port_test_main and the tests array at the end of the file.
   The array lists the individual tests first. t_linux_names groups the calls
   specific to builds with Linux names. t_host_names groups the other tests
   that compare results with the PC's own library.

   The compiler itself writes some of the calls. t_memcpy assigns a structure, which
   becomes a call of memcpy or, with Linux names, can be an inline copy. t_atexit covers
   two static objects, whose destructors are registered through atexit or, with Linux
   names, through __cxa_atexit.

   Each line reports whether a function does what the game relies on, a call count
   and a stack check. For compiler-generated calls, the tests supply the expected
   counts. They check the stack around the calls to the guarded function, but not
   around destructor registration. The pure virtual call runs in a child process.
   The parent reports zero calls and checks the child's exit status instead.
   The tests also try edge cases for functions the game seldom or never calls
   and compare the results with the PC's own library (runtime_host_test.c). The math functions that port/compat/math.h
   writes as instructions are not here: port/compat/msvc_runtime_test.cpp has them. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))

static void say(const char *text)
{
	unsigned long n = 0;
	while (text[n])
		n++;
	write(1, text, n);
}

/* a name's line, which runtime_answers (../linux_names.py) reads */
static void report(const char *name, int calls, bool good, bool same_sp, const char *detail)
{
	char line[256];
	snprintf(line, sizeof(line), "%s %s calls %d sp %s%s%s\n", name, good ? "ok" : "FAIL", calls,
		same_sp ? "same" : "differs", detail[0] ? " " : "", detail);
	say(line);
}

/* Calls a function with 16 bytes of arguments and the stack pointer 4 bytes past
   a 16-byte boundary, as in the game's code. Returns the value in EDX:EAX.
   If TOP is nonnull, stores the value from the top of the x87 stack there.
   The 28 bytes taken below the boundary are 12 of padding and the 16 of arguments.
   A function that assumes its arguments are aligned can fault here.
   Such a fault ends this program. */
static unsigned long long off_boundary_call(unsigned long function, const unsigned long *arguments, double *top)
{
	unsigned long eax = function, edx = 0;
	const unsigned long *ecx = arguments;

#define OFF_BOUNDARY_CALL(store, input) \
	__asm__ __volatile__( \
		"movl %%esp, %%esi\n\t" \
		"andl $-16, %%esp\n\t" \
		"subl $28, %%esp\n\t" \
		"movl 0(%%ecx), %%edx\n\tmovl %%edx, 0(%%esp)\n\t" \
		"movl 4(%%ecx), %%edx\n\tmovl %%edx, 4(%%esp)\n\t" \
		"movl 8(%%ecx), %%edx\n\tmovl %%edx, 8(%%esp)\n\t" \
		"movl 12(%%ecx), %%edx\n\tmovl %%edx, 12(%%esp)\n\t" \
		"call *%%eax\n\t" \
		store \
		"movl %%esi, %%esp" \
		: "+a"(eax), "+d"(edx), "+c"(ecx) \
		: input \
		: "esi", "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7")
	if (top)
		OFF_BOUNDARY_CALL("fstpl (%%edi)\n\t", "D"(top));
	else
		OFF_BOUNDARY_CALL("", );
#undef OFF_BOUNDARY_CALL
	return ((unsigned long long)edx << 32) | eax;
}

/* the arguments come through volatile objects, so the compiler folds no call */
static volatile double v_half = 0.5, v_one = 1.0, v_two = 2.0, v_three = 3.0, v_ten = 10.0;
static volatile long v_count = 37;
static const char *volatile v_version = "version", *volatile v_version2 = "versioN", *volatile v_halo = "halo";
static const char *volatile v_two_words = "halo two", *volatile v_too = "halo too";

struct port_test_block { unsigned char bytes[1024]; };
static port_test_block block_a, block_b;

/* Check the stack pointer across one statement, keeping any earlier mismatch.
   Both readings must be in the caller, even in an unoptimized build. */
#define CHECK_STACK(differs, statement) \
	do { \
		long sp_a_, sp_b_; \
		PORT_TEST_SP(sp_a_); \
		statement; \
		PORT_TEST_SP(sp_b_); \
		if (sp_a_ != sp_b_) \
			(differs) = true; \
	} while (0)

static void t_memset(void)
{
	static unsigned char buffer[64];
	bool sp_differs = false;
	buffer[37] = 7;
	void *r;
	CHECK_STACK(sp_differs, r = memset(buffer, 0x5a, (size_t)v_count));
	bool good = r == buffer && buffer[0] == 0x5a && buffer[36] == 0x5a && buffer[37] == 7;
	report("memset", 1, good, !sp_differs, "");
}

static void t_memcpy(void)
{
	bool sp_differs = false;
	for (int i = 0; i < 1024; i++)
		block_a.bytes[i] = (unsigned char)(i * 7);
	CHECK_STACK(sp_differs, block_b = block_a);          /* the compiler's own copy: memcpy or an inline copy */
	bool good = block_b.bytes[0] == 0 && block_b.bytes[1023] == (unsigned char)(1023 * 7) &&
		block_b.bytes[500] == (unsigned char)(500 * 7);
	report("memcpy", 1, good, !sp_differs, "");
}

static void t_memmove(void)
{
	static char text[16] = "abcdefgh";
	bool sp_differs = false;
	void *r;
	CHECK_STACK(sp_differs, r = memmove(text + 2, text, (size_t)(v_count - 31)));
	bool good = r == text + 2 && text[0] == 'a' && text[1] == 'b' && text[2] == 'a' && text[7] == 'f';
	report("memmove", 1, good, !sp_differs, "overlapping, upward");
}

static void t_memcmp(void)
{
	bool sp_differs = false;
	int same, other;
	CHECK_STACK(sp_differs, same = memcmp(v_two_words, v_two_words, 8));
	CHECK_STACK(sp_differs, other = memcmp(v_two_words, v_too, 8));
	report("memcmp", 2, same == 0 && other != 0, !sp_differs, "zero for equal blocks only");
}

static void t_strcmp(void)
{
	bool sp_differs = false;
	int same, other;
	CHECK_STACK(sp_differs, same = strcmp(v_version, v_version));
	CHECK_STACK(sp_differs, other = strcmp(v_version, v_version2));
	report("strcmp", 2, same == 0 && other != 0, !sp_differs, "zero for equal text only");
}

static void t_strlen(void)
{
	bool sp_differs = false;
	size_t n;
	CHECK_STACK(sp_differs, n = strlen(v_halo));
	report("strlen", 1, n == 4, !sp_differs, "");
}

static void t_strncpy(void)
{
	static char field[8];
	bool sp_differs = false;
	for (int i = 0; i < 8; i++)
		field[i] = 'x';
	CHECK_STACK(sp_differs, strncpy(field, v_halo + 2, 5));
	bool padded = field[0] == 'l' && field[1] == 'o' && !field[2] && !field[3] && !field[4] && field[5] == 'x';
	char *r;
	CHECK_STACK(sp_differs, r = strncpy(field, v_two_words, 5));
	bool full = r == field && field[4] == ' ' && field[5] == 'x';
	report("strncpy", 2, padded && full, !sp_differs, "pads with zeros; a full field gets none");
}

static void t_strrchr(void)
{
	static const char *volatile path = "maps\\ui\\main";
	bool sp_differs = false;
	const char *r;
	CHECK_STACK(sp_differs, r = strrchr(path, '\\'));
	report("strrchr", 1, r == path + 7, !sp_differs, "the last separator");
}

static void t_strspn(void)
{
	bool sp_differs = false;
	static const char *volatile text = " \t x y", *volatile delimiters = " \t";
	size_t n;
	CHECK_STACK(sp_differs, n = strspn(text, delimiters));
	report("strspn", 1, n == 3, !sp_differs, "");
}

static void t_strpbrk(void)
{
	static const char *volatile text = "abc,def;g", *volatile delimiters = ";,";
	bool sp_differs = false;
	const char *r;
	CHECK_STACK(sp_differs, r = strpbrk(text, delimiters));
	report("strpbrk", 1, r == text + 3, !sp_differs, "");
}

static void t_strstr(void)
{
	static const char *volatile text = "objects\\scenery\\crate", *volatile part = "scenery", *volatile none = "vehicle";
	bool sp_differs = false;
	const char *r, *n;
	CHECK_STACK(sp_differs, r = strstr(text, part));
	CHECK_STACK(sp_differs, n = strstr(text, none));
	report("strstr", 2, r == text + 8 && n == 0, !sp_differs, "the first place, or null");
}

#define PORT_TEST_MATH(name, call, check, detail) \
	static void t_##name(void) \
	{ \
		bool sp_differs = false; \
		char text[96]; \
		double r; \
		CHECK_STACK(sp_differs, r = call); \
		snprintf(text, sizeof(text), "%.17g %s", r, detail); \
		report(#name, 1, check, !sp_differs, text); \
	}

PORT_TEST_MATH(sqrt, sqrt(v_two + v_one / 4), r == 1.5, "")
PORT_TEST_MATH(exp, exp(v_half - v_half), r == 1.0, "")
extern "C" double __cdecl exp2(double x);   /* the port's compiler can write it for pow(2.0, x) */
PORT_TEST_MATH(exp2, exp2(v_ten), r == 1024.0, "two to the power")
PORT_TEST_MATH(floor, floor(-v_three / v_two), r == -2.0, "toward minus infinity")
PORT_TEST_MATH(ceil, ceil(-v_three / v_two), r == -1.0, "toward plus infinity")
/* two arguments are 16 bytes: called once more by off_boundary_call, for the same result */
#define PORT_TEST_MATH2(name, x_value, y_value, check, detail) \
	static void t_##name(void) \
	{ \
		bool sp_differs = false; \
		char text[128]; \
		union { double d[2]; unsigned long u[4]; } arguments; \
		double off = 0.0; \
		double (__cdecl *function)(double, double) = name; \
		arguments.d[0] = x_value; \
		arguments.d[1] = y_value; \
		double r; \
		CHECK_STACK(sp_differs, r = name(arguments.d[0], arguments.d[1])); \
		off_boundary_call((unsigned long)function, arguments.u, &off); \
		snprintf(text, sizeof(text), "%.17g %s%sagain from a stack 4 bytes off 16, %s", r, detail, \
			detail[0] ? "; " : "", off == r ? "the same" : "differs"); \
		report(#name, 2, (check) && off == r, !sp_differs, text); \
	}

PORT_TEST_MATH2(pow, v_two, v_ten, r == 1024.0, "")
PORT_TEST_MATH2(fmod, -v_ten + v_three, v_three, r == -1.0, "the sign of the first argument")

static void t_time(void)
{
	bool sp_differs = false;
	long stored = 0;
	long now, again;
	CHECK_STACK(sp_differs, now = (long)time(0));
	CHECK_STACK(sp_differs, again = (long)time((time_t *)&stored));
	char text[64];
	snprintf(text, sizeof(text), "%ld", now);
	report("time", 2, now > 0 && again >= now && again - now < 5 && stored == again, !sp_differs, text);
}

/* atexit: the destructors of these two are registered in this order before main starts,
   and run in the other */
struct port_test_static
{
	const char *name;
	port_test_static(const char *n) : name(n) {}
	~port_test_static() { say("atexit ran "); say(name); say("\n"); }
};
static port_test_static first_static("first"), second_static("second");

static void t_atexit(void)
{
	report("atexit", 2, first_static.name[0] == 'f' && second_static.name[0] == 's', true,
		"registered before main; see the lines after the run");
}

/* ---- compared with the PC's own ----

   Each function below is called as the game calls it. Some also get edge cases. Many calls
   are repeated through port_test_host_NAME (runtime_host_test.c). For each name three
   things are kept: how often it was called, whether a call moved the stack pointer, and
   the line of the first check that failed. The comparisons read through volatile
   pointers, so that no compiler makes a library's call of them. */
extern "C" {
int __cdecl port_test_host_atoi(const char *text);
void *__cdecl port_test_host_calloc(size_t count, size_t size);
void __cdecl port_test_host_free(void *address);
FILE *__cdecl port_test_host_fopen(const char *name, const char *mode);
int __cdecl port_test_host_fclose(FILE *file);
int __cdecl port_test_host_fflush(FILE *file);
char *__cdecl port_test_host_fgets(char *text, int count, FILE *file);
size_t __cdecl port_test_host_fread(void *data, size_t size, size_t count, FILE *file);
size_t __cdecl port_test_host_fwrite(const void *data, size_t size, size_t count, FILE *file);
int __cdecl port_test_host_fseek(FILE *file, long offset, int origin);
long __cdecl port_test_host_ftell(FILE *file);
int __cdecl port_test_host_fscanf_none(FILE *file, const char *format);
int __cdecl port_test_host_fscanf_long(FILE *file, const char *format, long *value);
int __cdecl port_test_host_printf_text(const char *format, const char *text);
int __cdecl port_test_host_sprintf_byte(char *buffer, const char *format, int byte, int separator);
int __cdecl port_test_host_sprintf_width(char *buffer, const char *format, int width, const char *text);
int __cdecl port_test_host_vsprintf(char *buffer, const char *format, va_list arguments);
char *__cdecl port_test_host_strchr(const char *text, int character);
char *__cdecl port_test_host_strcpy(char *destination, const char *source);
int __cdecl port_test_host_strncmp(const char *a, const char *b, size_t count);
}

/* Use the same order for the counters and the names printed in the report. */
#define HOST_FUNCTIONS(entry) \
	entry(atoi) entry(calloc) entry(free) entry(fclose) entry(fflush) entry(fgets) entry(fread) entry(fscanf) \
	entry(fseek) entry(ftell) entry(fwrite) entry(printf) entry(sprintf) entry(vsprintf) \
	entry(strchr) entry(strcpy) entry(strncmp)
#define HOST_INDEX(name) n_##name,
#define HOST_NAME(name) #name,
enum { HOST_FUNCTIONS(HOST_INDEX) n_count };
static const char *const host_names[n_count] = { HOST_FUNCTIONS(HOST_NAME) };
#undef HOST_NAME
#undef HOST_INDEX
#undef HOST_FUNCTIONS

static int game_calls[n_count], game_bad_line[n_count];
static bool game_sp_differs[n_count];

/* Count each wrapped statement and check the stack pointer around it.
   The guard calls and destructor registrations have separate expected counts. */
#define RECORD_CALL(calls, differs, n, statement) \
	do { \
		CHECK_STACK(differs[n], statement); \
		calls[n]++; \
	} while (0)
/* keeps the line of a name's first check that fails */
#define RECORD_CHECK(bad_line, n, condition) \
	do { \
		if (!(condition) && !bad_line[n]) \
			bad_line[n] = __LINE__; \
	} while (0)

#define GAME_CALL(n, statement) RECORD_CALL(game_calls, game_sp_differs, n, statement)
#define CHECK(n, condition) RECORD_CHECK(game_bad_line, n, condition)

static bool same_bytes(const void *a, const void *b, unsigned long count)
{
	const volatile unsigned char *x = (const volatile unsigned char *)a, *y = (const volatile unsigned char *)b;
	for (unsigned long i = 0; i < count; i++)
		if (x[i] != y[i])
			return false;
	return true;
}

static bool all_zero(const void *a, unsigned long count)
{
	const volatile unsigned char *x = (const volatile unsigned char *)a;
	for (unsigned long i = 0; i < count; i++)
		if (x[i])
			return false;
	return true;
}

static void fill(void *a, unsigned long count, int value)
{
	volatile unsigned char *x = (volatile unsigned char *)a;
	for (unsigned long i = 0; i < count; i++)
		x[i] = (unsigned char)value;
}

/* Make writes beyond the terminating zero visible in the full-buffer comparison. */
static void prepare_output_buffers(char *mine, char *host, unsigned long size)
{
	fill(mine, size, 'x');
	fill(host, size, 'x');
}

static int sign(int x)
{
	return x < 0 ? -1 : x > 0;
}

static void t_atoi(void)
{
	static const char *volatile texts[] = { "1024", "  -42x", "+7", "", "abc", "2147483647", "0010", "\t\n 5", "-0" };
	static const int want[] = { 1024, -42, 7, 0, 0, 2147483647, 10, 5, 0 };
	for (unsigned i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
		int r = 0;
		GAME_CALL(n_atoi, r = atoi(texts[i]));
		CHECK(n_atoi, r == port_test_host_atoi(texts[i]) && r == want[i]);
	}
}

/* Checks calloc and free, which the game's zlib uses by default. The game's calls and
   the PC's own share one heap, so each frees the other's blocks. */
static void t_calloc_free(void)
{
	static volatile size_t three = 3, five = 5, none = 0, four = 4, big = 0x10000, big2 = 0x10001;
	void *block = 0, *empty = 0, *huge = (void *)1;
	GAME_CALL(n_calloc, block = calloc(three, five));
	CHECK(n_calloc, block != 0 && all_zero(block, 15));
	void *host_block = port_test_host_calloc(three, five);
	CHECK(n_calloc, host_block != 0 && all_zero(host_block, 15));
	if (block)
		fill(block, 15, 0x5a);
	GAME_CALL(n_calloc, empty = calloc(none, four));
	void *host_empty = port_test_host_calloc(none, four);
	CHECK(n_calloc, (empty == 0) == (host_empty == 0));
	GAME_CALL(n_calloc, huge = calloc(big, big2));      /* the product is past 32 bits: no room */
	CHECK(n_calloc, huge == 0 && port_test_host_calloc(big, big2) == 0);
	static void *volatile null_block = 0;               /* a constant null GCC leaves uncalled */
	GAME_CALL(n_free, free(null_block));
	GAME_CALL(n_free, free(block));
	GAME_CALL(n_free, free(host_block));                 /* a block of the host's calloc */
	GAME_CALL(n_free, free(empty));
	port_test_host_free(host_empty);
	void *again = 0;
	GAME_CALL(n_calloc, again = calloc(three, five));   /* the heap still serves zeroed blocks */
	CHECK(n_calloc, again != 0 && all_zero(again, 15));
	port_test_host_free(again);                        /* and the host frees the game's */
}

static void t_strchr(void)
{
	static const char *volatile text = "maps\\qrs\xe9.";
	static volatile int characters[] = { '\\', 'z', 0, (int)(char)0xe9, 0x100 + '.', 'm' };
	static const int want[] = { 4, -1, 10, 8, 9, 0 };
	for (unsigned i = 0; i < sizeof(characters) / sizeof(characters[0]); i++) {
		char *r = 0;
		GAME_CALL(n_strchr, r = strchr(text, characters[i]));
		CHECK(n_strchr, r == port_test_host_strchr(text, characters[i]) &&
			r == (want[i] < 0 ? (char *)0 : (char *)text + want[i]));
	}
}

static void t_strcpy(void)
{
	static const char *volatile texts[] = { "", "halo two", "a" };
	char mine[16], host[16];
	for (unsigned i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
		char *r = 0;
		prepare_output_buffers(mine, host, sizeof(mine));
		GAME_CALL(n_strcpy, r = strcpy(mine, texts[i]));
		char *h = port_test_host_strcpy(host, texts[i]);
		CHECK(n_strcpy, r == mine && h == host && same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_strcpy, mine[0] == 'a' && mine[1] == 0 && mine[2] == 'x');   /* nothing past the zero */
}

static void t_strncmp(void)
{
	struct pair { const char *a, *b; unsigned long count; int want; };
	static const pair pairs[] = {
		{ "abc", "abd", 2, 0 }, { "abc", "abd", 3, -1 }, { "\xe9", "z", 1, 1 }, { "z", "\xe9", 1, -1 },
		{ "ab", "abc", 3, -1 }, { "abc", "abc", 0, 0 }, { "gamertag\0x", "gamertag\0y", 16, 0 },
		{ "Halo", "halo", 4, -1 },
	};
	static const pair *volatile table = pairs;
	for (unsigned i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
		int r = 0;
		GAME_CALL(n_strncmp, r = strncmp(table[i].a, table[i].b, table[i].count));
		CHECK(n_strncmp, sign(r) == sign(port_test_host_strncmp(table[i].a, table[i].b, table[i].count)) &&
			sign(r) == table[i].want);
	}
}

/* Closes the game's file and then the host's, which it is compared with. If the game's fails to close, the host's stays open. */
static void close_file_pair(FILE *mine, FILE *host)
{
	int r;
	GAME_CALL(n_fclose, r = fclose(mine));
	CHECK(n_fclose, r == 0 && port_test_host_fclose(host) == 0);
}

/* Checks fscanf, fgets and fclose the way the game reads its launch file
   (src/main/game_loop.cpp): it skips two words and reads the third line with its end.
   Then come a scanned number, a read cut short, the end of the file, an empty file
   and files that end before the third line. */
static void t_launch_file(void)
{
	static const char *volatile skip = "%*s\n%*s\n", *volatile number = "%ld";
	static const char launch[] = "map_name\r\nscenario\r\nscript_one\r\n  -123 rest of it\n";
	FILE *w = port_test_host_fopen("runtime-launch.txt", "wb");
	port_test_host_fwrite(launch, 1, sizeof(launch) - 1, w);
	port_test_host_fclose(w);
	w = port_test_host_fopen("runtime-empty.txt", "wb");
	port_test_host_fclose(w);
	FILE *mine = port_test_host_fopen("runtime-launch.txt", "r"), *host = port_test_host_fopen("runtime-launch.txt", "r");
	CHECK(n_fscanf, mine != 0 && host != 0);
	if (!mine || !host)
		return;
	char line[256], host_line[256];
	int r = -2;
	char *g = 0;
	long value = 0, host_value = 0;
	GAME_CALL(n_fscanf, r = fscanf(mine, skip));
	CHECK(n_fscanf, r == 0 && r == port_test_host_fscanf_none(host, skip));
	prepare_output_buffers(line, host_line, sizeof(line));
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));
	char *h = port_test_host_fgets(host_line, 255, host);
	CHECK(n_fgets, g == line && h == host_line && same_bytes(line, host_line, sizeof(line)) &&
		same_bytes(line, "script_one\r\n", 13));        /* the line's end kept */
	GAME_CALL(n_fscanf, r = fscanf(mine, number, &value));
	CHECK(n_fscanf, r == 1 && value == -123 && r == port_test_host_fscanf_long(host, number, &host_value) &&
		host_value == value);
	GAME_CALL(n_fgets, g = fgets(line, 5, mine));       /* four characters and a zero */
	h = port_test_host_fgets(host_line, 5, host);
	CHECK(n_fgets, g == line && h == host_line && same_bytes(line, host_line, 5) && same_bytes(line, " res", 5));
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));
	h = port_test_host_fgets(host_line, 255, host);
	CHECK(n_fgets, g == line && same_bytes(line, "t of it\n", 9) && same_bytes(line, host_line, 9));
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));     /* the end: null */
	CHECK(n_fgets, g == 0 && port_test_host_fgets(host_line, 255, host) == 0);
	GAME_CALL(n_fscanf, r = fscanf(mine, skip));         /* the end: EOF, not 0 */
	CHECK(n_fscanf, r == -1 && r == port_test_host_fscanf_none(host, skip));
	close_file_pair(mine, host);
	FILE *empty = port_test_host_fopen("runtime-empty.txt", "r");
	FILE *host_empty = port_test_host_fopen("runtime-empty.txt", "r");
	GAME_CALL(n_fscanf, r = fscanf(empty, skip));
	CHECK(n_fscanf, r == -1 && r == port_test_host_fscanf_none(host_empty, skip));
	close_file_pair(empty, host_empty);
	/* a file that ends before its third line: whatever the skip answers,
	   the game's whole test finds no line, so it reads no name */
	static const char *const shorts[] = { "", "map_name", "map_name\r\n", "map_name\r\nscenario", "map_name\r\nscenario\r\n" };
	for (unsigned i = 0; i < sizeof(shorts) / sizeof(shorts[0]); i++) {
		unsigned long length = 0;
		while (((const volatile char *)shorts[i])[length])
			length++;
		w = port_test_host_fopen("runtime-short.txt", "wb");
		port_test_host_fwrite(shorts[i], 1, length, w);
		port_test_host_fclose(w);
		FILE *brief = port_test_host_fopen("runtime-short.txt", "r");
		GAME_CALL(n_fscanf, r = fscanf(brief, skip));
		GAME_CALL(n_fgets, g = fgets(line, 255, brief));
		CHECK(n_fgets, g == 0);
		GAME_CALL(n_fclose, r = fclose(brief));
	}
}

enum { seek_begin = 0, seek_current = 1, seek_end = 2 };

/* Write ten bytes, overwrite two and check the position after each seek, including a refused one. */
static void write_and_seek(FILE *mine, FILE *host)
{
	static const char data[] = "0123456789";
	size_t n = 99;
	int r = -2;
	long t = -2;
	GAME_CALL(n_fwrite, n = fwrite(data, 1, 10, mine));
	CHECK(n_fwrite, n == 10 && n == port_test_host_fwrite(data, 1, 10, host));
	GAME_CALL(n_fwrite, n = fwrite(data, 1, 0, mine));   /* nothing: 0, which the game takes as the end */
	CHECK(n_fwrite, n == 0 && n == port_test_host_fwrite(data, 1, 0, host));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, 2, seek_begin));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 2, seek_begin));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 2 && t == port_test_host_ftell(host));
	{
		/* from a stack 4 bytes off a 16-byte boundary: four arguments, 16 bytes */
		size_t (__cdecl *function)(const void *, size_t, size_t, FILE *) = fwrite;
		unsigned long arguments[4] = { (unsigned long)"XY", 1, 2, (unsigned long)mine };
		GAME_CALL(n_fwrite, n = (size_t)off_boundary_call((unsigned long)function, arguments, 0));
	}
	CHECK(n_fwrite, n == 2 && n == port_test_host_fwrite("XY", 1, 2, host));
	GAME_CALL(n_fseek, r = fseek(mine, 0, seek_end));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 0, seek_end));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, -3, seek_current));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, -3, seek_current));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 7 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, -20, seek_begin));          /* before the start: refused, the place kept */
	CHECK(n_fseek, r != 0 && port_test_host_fseek(host, -20, seek_begin) != 0);
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 7 && t == port_test_host_ftell(host));
}

/* Check that a separate reader sees all ten bytes after the flush, before the writer closes. */
static void check_flushed_bytes(FILE *mine, FILE *host)
{
	int r;
	size_t n;
	GAME_CALL(n_fflush, r = fflush(mine));
	CHECK(n_fflush, r == 0 && r == port_test_host_fflush(host));
	FILE *peek = port_test_host_fopen("runtime-debug-a.bin", "rb");
	char bytes[16];
	CHECK(n_fflush, peek != 0);
	if (!peek)
		return;
	GAME_CALL(n_fread, n = fread(bytes, 1, 16, peek));
	CHECK(n_fflush, n == 10 && same_bytes(bytes, "01XY456789", 10));
	GAME_CALL(n_fclose, r = fclose(peek));
}

/* Check short reads, end of file and the count of whole four-byte elements. */
static void check_debug_reads(FILE *mine, FILE *host)
{
	char bytes[16], host_bytes[16];
	size_t n;
	int r;
	long t;
	fill(bytes, sizeof(bytes), 0);
	fill(host_bytes, sizeof(host_bytes), 0);
	GAME_CALL(n_fread, n = fread(bytes, 1, 4, mine));
	CHECK(n_fread, n == 4 && n == port_test_host_fread(host_bytes, 1, 4, host) && same_bytes(bytes, host_bytes, 16));
	GAME_CALL(n_fseek, r = fseek(mine, 8, seek_begin));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 8, seek_begin));
	{
		/* two bytes are left; from a stack 4 bytes off a 16-byte boundary */
		size_t (__cdecl *function)(void *, size_t, size_t, FILE *) = fread;
		unsigned long arguments[4] = { (unsigned long)bytes, 1, 4, (unsigned long)mine };
		GAME_CALL(n_fread, n = (size_t)off_boundary_call((unsigned long)function, arguments, 0));
	}
	CHECK(n_fread, n == 2 && n == port_test_host_fread(host_bytes, 1, 4, host) && same_bytes(bytes, host_bytes, 16));
	GAME_CALL(n_fread, n = fread(bytes, 1, 4, mine));     /* none: 0, the game's end */
	CHECK(n_fread, n == 0 && n == port_test_host_fread(host_bytes, 1, 4, host));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, 0, seek_begin));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 0, seek_begin));
	GAME_CALL(n_fread, n = fread(bytes, 4, 3, mine));     /* whole elements only */
	CHECK(n_fread, n == 2 && n == port_test_host_fread(host_bytes, 4, 3, host) && same_bytes(bytes, host_bytes, 16));
}

/* Compares the debug file writer's and reader's calls with the PC's own on a second file
   (src/physics_library/base/physlib_stdio_writer.cpp, src/physics_library/base/physlib_stdio_reader.cpp).
   Checks the file position after seeks, what a reader sees after a flush and what a read past the end returns. */
static void t_debug_files(void)
{
	FILE *mine = port_test_host_fopen("runtime-debug-a.bin", "wb");
	FILE *host = port_test_host_fopen("runtime-debug-b.bin", "wb");
	CHECK(n_fwrite, mine != 0 && host != 0);
	if (!mine || !host)
		return;
	write_and_seek(mine, host);
	check_flushed_bytes(mine, host);
	close_file_pair(mine, host);
	mine = port_test_host_fopen("runtime-debug-a.bin", "rb");
	host = port_test_host_fopen("runtime-debug-b.bin", "rb");
	CHECK(n_fread, mine != 0 && host != 0);
	if (!mine || !host)
		return;
	check_debug_reads(mine, host);
	close_file_pair(mine, host);
}

/* Formats text in a buffer by passing a variable argument list to vsprintf, as the game
   does (src/physics_library/base/physlib_string_format_and_compare.cpp). host_format does the same with
   the PC's own vsprintf. */
static int __cdecl game_format(char *buffer, const char *format, ...)
{
	va_list arguments;
	int r = 0;
	va_start(arguments, format);
	GAME_CALL(n_vsprintf, r = vsprintf(buffer, format, arguments));
	va_end(arguments);
	return r;
}

static int __cdecl host_format(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int r = port_test_host_vsprintf(buffer, format, arguments);
	va_end(arguments);
	return r;
}

static void t_print(void)
{
	static const char *volatile text = "%s", *volatile line = "runtime printf says halo\n", *volatile nothing = "";
	static const char *volatile byte = "%02x%c", *volatile width = "%*s", *volatile hex = "0x%x";
	static const char *volatile mixed = "%s|%d|%c|%5.2s|%%";
	static volatile unsigned long ids[] = { 0, 0x1234, 0xffffffff };
	char mine[32], host[32];
	int r = -2;
	GAME_CALL(n_printf, r = printf(text, line));
	CHECK(n_printf, r == 25 && r == port_test_host_printf_text(text, line));
	GAME_CALL(n_printf, r = printf(text, nothing));
	CHECK(n_printf, r == 0 && r == port_test_host_printf_text(text, nothing));
	static const int bytes[][2] = { { 5, ':' }, { 0xab, 0 }, { 0, ':' } };
	for (unsigned i = 0; i < 3; i++) {
		prepare_output_buffers(mine, host, sizeof(mine));
		GAME_CALL(n_sprintf, r = sprintf(mine, byte, bytes[i][0], (char)bytes[i][1]));
		CHECK(n_sprintf, r == 3 && r == port_test_host_sprintf_byte(host, byte, bytes[i][0], (char)bytes[i][1]) &&
			same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_sprintf, same_bytes(mine, "00:", 4));
	prepare_output_buffers(mine, host, sizeof(mine));
	GAME_CALL(n_sprintf, r = sprintf(mine, width, 6, "ab"));
	CHECK(n_sprintf, r == 6 && r == port_test_host_sprintf_width(host, width, 6, "ab") &&
		same_bytes(mine, host, sizeof(mine)) && same_bytes(mine, "    ab", 7));
	for (unsigned i = 0; i < 3; i++) {
		prepare_output_buffers(mine, host, sizeof(mine));
		r = game_format(mine, hex, ids[i]);
		CHECK(n_vsprintf, r == host_format(host, hex, ids[i]) && same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_vsprintf, r == 10 && same_bytes(mine, "0xffffffff", 11));
	prepare_output_buffers(mine, host, sizeof(mine));
	r = game_format(mine, mixed, "halo", -2, 'c', "abc");
	CHECK(n_vsprintf, r == host_format(host, mixed, "halo", -2, 'c', "abc") && same_bytes(mine, host, sizeof(mine)) &&
		same_bytes(mine, "halo|-2|c|   ab|%", 18));
}

/* Prints the report's line for one compared function. counted says whether its number
   of calls is right. failed_line is the line of its first failed check, or 0 if none
   failed. A failed check takes the place of the success message. */
static void report_comparison(const char *name, int calls, bool counted, bool sp_differs, int failed_line,
	const char *success = 0)
{
	char failure[96];
	const char *detail = success ? success : "the host's results";
	if (failed_line) {
		snprintf(failure, sizeof(failure), "against the host's: line %d differs", failed_line);
		detail = failure;
	}
	report(name, calls, counted && !failed_line, !sp_differs, detail);
}

#if defined(PORT_TEST_LINUX_NAMES)
/* ---- what only a build with Linux names calls ----

   The last part of port/link/game_runtime.c: what the game's objects of GCC and of clang's
   linux target call besides. Checked and kept as above. */
extern "C" {
float __cdecl port_test_host_floorf(float x);
float __cdecl port_test_host_floor_float(float x);
void *__cdecl port_test_host_new(size_t size);
void *__cdecl port_test_host_new_array(size_t size);
void __cdecl port_test_host_delete(void *block);
void __cdecl port_test_host_delete_array(void *block);
long long __cdecl port_test_host_divdi3(long long dividend, long long divisor);
unsigned long long __cdecl port_test_host_udivdi3(unsigned long long dividend, unsigned long long divisor);
int __cdecl port_test_host_pure_virtual_status(void);
long long __cdecl __divdi3(long long dividend, long long divisor);   /* the compiler's own helpers, by address */
unsigned long long __cdecl __udivdi3(unsigned long long dividend, unsigned long long divisor);
int __cdecl fork(void);
int __cdecl waitpid(int pid, int *status, int options);
void __cdecl _exit(int status);
int __cdecl setrlimit(int resource, const void *limit);
}

/* Pair each counter with the symbol the Linux linker sees. */
#define LINUX_FUNCTIONS(entry) \
	entry(l_floorf, "floorf") \
	entry(l_new, "_Znwj") \
	entry(l_new_array, "_Znaj") \
	entry(l_delete, "_ZdlPv") \
	entry(l_delete_array, "_ZdaPv") \
	entry(l_cxa_atexit, "__cxa_atexit") \
	entry(l_guard_acquire, "__cxa_guard_acquire") \
	entry(l_guard_release, "__cxa_guard_release") \
	entry(l_pure_virtual, "__cxa_pure_virtual") \
	entry(l_divdi3, "__divdi3") \
	entry(l_udivdi3, "__udivdi3")
#define LINUX_INDEX(index, name) index,
#define LINUX_NAME(index, name) name,
enum { LINUX_FUNCTIONS(LINUX_INDEX) l_count };
static const char *const linux_names[l_count] = { LINUX_FUNCTIONS(LINUX_NAME) };
#undef LINUX_NAME
#undef LINUX_INDEX
#undef LINUX_FUNCTIONS

static int linux_calls[l_count], linux_bad_line[l_count];
static bool linux_sp_differs[l_count];

#define LINUX_CALL(n, statement) RECORD_CALL(linux_calls, linux_sp_differs, n, statement)
#define LINUX_CHECK(n, condition) RECORD_CHECK(linux_bad_line, n, condition)

static bool same_float(float a, float b)
{
	union { float f; unsigned long u; } x, y;
	x.f = a;
	y.f = b;
	return x.u == y.u || (a != a && b != b);
}

/* floorf: the same as the PC's own, and as floor in double cut to a float, which is what
   port/compat/math.h makes of it (the PC's code works that out, since the calls of floor
   are counted here). GCC takes that form and never calls floorf, so this is for clang. */
static void t_floorf(void)
{
#if defined(__clang__)
	static volatile float values[] = { -1.5f, 2.5f, -0.0f, 0.75f, -0.25f, 1e30f, -1e-30f, 8388609.0f, -8388607.5f,
		16777215.0f, 0.5f, -3.0f };
	static volatile float zero = 0.0f;
	float r = 0.0f;
	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
		float x = values[i];
		LINUX_CALL(l_floorf, r = floorf(x));
		LINUX_CHECK(l_floorf, same_float(r, port_test_host_floorf(x)) && same_float(r, port_test_host_floor_float(x)));
	}
	float nan = zero / zero;
	LINUX_CALL(l_floorf, r = floorf(nan));
	LINUX_CHECK(l_floorf, r != r && same_float(r, port_test_host_floorf(nan)));
	LINUX_CALL(l_floorf, r = floorf(values[0]));
	LINUX_CHECK(l_floorf, r == -2.0f);
#endif
}

/* operator new and delete: a block of the size asked for, or null where there is no
   memory; and the release of a block and of null */
static volatile size_t v_size = 100, v_zero_size = 0, v_huge = 0xfffffff0u;
static void *volatile v_nothing = 0;

static void t_new_delete(void)
{
	int *p = 0;
	char *a = 0, *z = 0, *huge = 0;
	void *b = 0, *c = 0;
	LINUX_CALL(l_new, p = new int(5));
	LINUX_CHECK(l_new, p != 0 && *p == 5);
	LINUX_CALL(l_delete, delete p);
	LINUX_CALL(l_new_array, a = new char[v_size]);
	LINUX_CHECK(l_new_array, a != 0);
	if (a) {
		fill(a, v_size, 0x5a);
		LINUX_CHECK(l_new_array, a[0] == 0x5a && a[99] == 0x5a);
	}
	LINUX_CALL(l_delete_array, delete[] a);
	/* no bytes: a block of its own, as the host's gives one */
	LINUX_CALL(l_new_array, z = new char[v_zero_size]);
	void *host_z = port_test_host_new_array(0);
	LINUX_CHECK(l_new_array, z != 0 && host_z != 0 && (void *)z != host_z);
	port_test_host_delete_array(host_z);
	LINUX_CALL(l_delete_array, delete[] z);
	LINUX_CALL(l_new, b = operator new(v_zero_size));
	LINUX_CALL(l_new, c = operator new(v_zero_size));
	LINUX_CHECK(l_new, b != 0 && c != 0 && b != c);
	LINUX_CALL(l_delete, operator delete(b));
	LINUX_CALL(l_delete, operator delete(c));
	/* Request all but 16 bytes of the 32-bit address space. The process
	   already occupies more than that, so both calls must return null.
	   The host's plain operator new would end the program. */
	LINUX_CALL(l_new_array, huge = new char[v_huge]);
	LINUX_CHECK(l_new_array, huge == 0 && port_test_host_new_array(v_huge) == 0);
	LINUX_CALL(l_new, b = operator new(v_huge));
	LINUX_CHECK(l_new, b == 0 && port_test_host_new(v_huge) == 0);
	/* null: nothing to release */
	LINUX_CALL(l_delete, operator delete(v_nothing));
	LINUX_CALL(l_delete_array, operator delete[](v_nothing));
	/* the host's own pair still works beside them */
	void *host_b = port_test_host_new(24);
	LINUX_CHECK(l_new, host_b != 0);
	port_test_host_delete(host_b);
}

/* a function's static variable is set once: the first call takes the guard and gives it
   back, and a later one only reads a byte of it */
static volatile int v_guard_runs;
static int port_test_guard_value(void)
{
	return ++v_guard_runs + 40;
}
static int port_test_guarded(void)
{
	static int value = port_test_guard_value();
	return value;
}

/* Both calls must see the same value from a single run of the initializer. */
static bool initialized_once(int first, int second)
{
	return first == 41 && second == 41 && v_guard_runs == 1;
}

static void t_guard(void)
{
	bool sp_differs = false;
	int first, second;
	CHECK_STACK(sp_differs, first = port_test_guarded());
	CHECK_STACK(sp_differs, second = port_test_guarded());
	linux_calls[l_guard_acquire] = linux_calls[l_guard_release] = 1;
	LINUX_CHECK(l_guard_acquire, initialized_once(first, second));
	LINUX_CHECK(l_guard_release, initialized_once(first, second));
	if (sp_differs)
		linux_sp_differs[l_guard_acquire] = linux_sp_differs[l_guard_release] = true;
}

/* a function that a class only declares, called from that class's constructor, in a child
   process: it must end as the PC's own __cxa_pure_virtual ends one, by an abort. No core
   file is written: the limit for one is 0 in both children */
struct port_test_pure
{
	port_test_pure() { call(); }
	void call() { slot(); }
	virtual void slot() = 0;
};
struct port_test_pure_derived : port_test_pure
{
	void slot() {}
};

static int pure_status = -1, host_pure_status = -1;

static void t_pure_virtual(void)
{
	enum { terminating_signal_mask = 0x7f, abort_signal = 6 };
	int pid = fork();
	if (pid == 0) {
		static const unsigned long no_core[2] = { 0, 0 };
		setrlimit(4, no_core);  /* 4: RLIMIT_CORE */
		port_test_pure_derived object;
		(void)object;
		_exit(0);
	}
	if (pid > 0 && waitpid(pid, &pure_status, 0) != pid)
		pure_status = -1;
	host_pure_status = port_test_host_pure_virtual_status();
	LINUX_CHECK(l_pure_virtual, (pure_status & terminating_signal_mask) == abort_signal &&
		pure_status == host_pure_status);
}

/* the 64-bit quotients, rounded toward zero, against the host's */
static void t_divide(void)
{
	static volatile long long dividends[] = { -7, 7, 0x7fffffffffffffffLL, -0x7fffffffffffffffLL, 1000000000000LL,
		-5, 0, 0x100000000LL };
	static volatile long long divisors[] = { 3, -3, 7, 0x100000001LL, -1000, 0x7fffffffffffffffLL, 1, -1 };
	static volatile unsigned long long udividends[] = { 7, 0xffffffffffffffffULL, 0x8000000000000000ULL,
		0x100000000ULL, 123456789012345ULL, 0 };
	static volatile unsigned long long udivisors[] = { 3, 1, 0xffffffffULL, 0x100000000ULL, 0xfffffffffffffffeULL,
		10 };
	long long q = 0;
	unsigned long long u = 0;
	for (unsigned i = 0; i < sizeof(dividends) / sizeof(dividends[0]); i++)
		for (unsigned j = 0; j < sizeof(divisors) / sizeof(divisors[0]); j++) {
			long long x = dividends[i], y = divisors[j];
			LINUX_CALL(l_divdi3, q = x / y);
			LINUX_CHECK(l_divdi3, q == port_test_host_divdi3(x, y));
		}
	long long x = dividends[0], y = divisors[0];
	LINUX_CALL(l_divdi3, q = x / y);
	LINUX_CHECK(l_divdi3, q == -2);
	y = divisors[1];
	LINUX_CALL(l_divdi3, q = x / y);
	LINUX_CHECK(l_divdi3, q == 2);
	for (unsigned i = 0; i < sizeof(udividends) / sizeof(udividends[0]); i++)
		for (unsigned j = 0; j < sizeof(udivisors) / sizeof(udivisors[0]); j++) {
			unsigned long long x = udividends[i], y = udivisors[j];
			LINUX_CALL(l_udivdi3, u = x / y);
			LINUX_CHECK(l_udivdi3, u == port_test_host_udivdi3(x, y));
		}
	unsigned long long ux = udividends[1], uy = udivisors[0];
	LINUX_CALL(l_udivdi3, u = ux / uy);
	LINUX_CHECK(l_udivdi3, u == 0x5555555555555555ULL);
	/* each from a stack 4 bytes off a 16-byte boundary: two 8-byte arguments */
	union { long long q[2]; unsigned long long u[2]; unsigned long words[4]; } arguments;
	long long (__cdecl *divide)(long long, long long) = __divdi3;
	arguments.q[0] = dividends[0];
	arguments.q[1] = divisors[0];
	LINUX_CALL(l_divdi3, q = (long long)off_boundary_call((unsigned long)divide, arguments.words, 0));
	LINUX_CHECK(l_divdi3, q == -2);
	unsigned long long (__cdecl *udivide)(unsigned long long, unsigned long long) = __udivdi3;
	arguments.u[0] = udividends[1];
	arguments.u[1] = udivisors[0];
	LINUX_CALL(l_udivdi3, u = off_boundary_call((unsigned long)udivide, arguments.words, 0));
	LINUX_CHECK(l_udivdi3, u == 0x5555555555555555ULL);
}

/* Whether the report has a line for this name of Linux's. floorf has one with clang alone, since GCC writes the function out
   in place and never calls it (t_floorf). */
static bool linux_name_is_reported(int n)
{
#if defined(__clang__)
	return true;
#else
	return n != l_floorf;
#endif
}

static void t_linux_names(void)
{
	t_floorf();
	t_new_delete();
	t_guard();
	t_pure_virtual();
	t_divide();
	/* the two static objects above registered their destructors before main */
	linux_calls[l_cxa_atexit] = 2;
	LINUX_CHECK(l_cxa_atexit, first_static.name[0] == 'f' && second_static.name[0] == 's');
	for (int n = 0; n < l_count; n++) {
		if (!linux_name_is_reported(n))
			continue;
		bool counted = n == l_pure_virtual ? linux_calls[n] == 0 : linux_calls[n] > 0;
		char status[96];
		const char *success = 0;
		if (n == l_pure_virtual) {
			snprintf(status, sizeof(status), "the child ended as the host's: status %d and %d", pure_status,
				host_pure_status);
			success = status;
		} else if (n == l_cxa_atexit)
			success = "registered before main; see the lines after the run";
		else if (n == l_guard_acquire || n == l_guard_release)
			success = "the initializer ran once in two calls";
		report_comparison(linux_names[n], linux_calls[n], counted, linux_sp_differs[n], linux_bad_line[n], success);
	}
}
#endif

static void t_host_names(void)
{
	t_atoi();
	t_calloc_free();
	t_strchr();
	t_strcpy();
	t_strncmp();
	t_launch_file();
	t_debug_files();
	t_print();
	for (int n = 0; n < n_count; n++) {
		report_comparison(host_names[n], game_calls[n], game_calls[n] > 0, game_sp_differs[n], game_bad_line[n]);
	}
}

static void (*const tests[])(void) = {
	t_memset, t_memcpy, t_memmove, t_memcmp, t_strcmp, t_strlen, t_strncpy, t_strrchr, t_strspn, t_strpbrk,
	t_strstr, t_sqrt, t_exp, t_exp2, t_floor, t_ceil, t_pow, t_fmod, t_time, t_atexit,
#if defined(PORT_TEST_LINUX_NAMES)
	t_linux_names,
#endif
	t_host_names,
};

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	for (unsigned i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
		tests[i]();
	say("done\n");
	return 0;
}
