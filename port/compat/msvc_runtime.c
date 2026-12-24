/* port/compat/msvc_runtime.c: the port's C runtime: the definitions behind
   the C library names that port/compat declares and the host's C library
   lacks or reads differently. Most of it is for an ELF host (Linux); a
   Windows build takes the part marked for every host.

   - The six Microsoft names the game calls: _control87 and _clearfp (x87
     control), _vsnprintf and _vsnwprintf (formatted print into a bounded
     buffer, floats printed as Microsoft's library prints them), _strnicmp
     and _wcsicmp (case-blind compares). Every host.
   - The wide (16-bit) text calls, under the port_ names port_crt.h gives
     them: the game's text is 16 bits a character and an ELF host's wcslen
     and kin read 32. ELF host only.
   - The standard calls whose host behaviour differs from Microsoft's in a
     way the game relies on, also under port_ names: rand (Microsoft's
     sequence and range) and memcpy (overlapping blocks copied as memmove
     does), ELF host only; and fopen (the console's drive paths, through the
     platform layer's mapping when it is linked), every host.
   - qsort, under the name port_qsort, every host: one sort, so that
     elements that compare equal come out in the same order on every host
     and with every C library version; up to eight of them as Microsoft's
     library leaves them.
   - What the game's __assume(0) becomes (msvc.h): port_assume_reached,
     which reports the place once and returns. Every host.
   - What clang's checks of a bool's value, of a call's type, of a float
     made an integer and of a function's stack frame call in a build that
     has them (HALO2_PORT_TYPE_CHECKS, port/probe.py): a place of the
     first three is reported once, the last ends the program. Every host.
   - What clang's code for the msvc targets calls by itself: _chkstk (the
     stack probe of a frame over 4 KB), _alldiv, _aulldiv, _allrem and
     _aullrem (64-bit division and remainder), ELF host only; exp2 (what
     clang makes of a power of two), Windows only; _purecall (a
     call through a pure virtual function's slot) and the C++ allocation
     functions under Microsoft's names, every host. operator delete knows
     the blocks operator new handed out and refuses any other address (an
     object in one of the game's pools) with a message. port/probe.py
     --objects lists them.

   It is host code: compile it for the host's own 32-bit ABI (clang
   --target=i686-linux-gnu, or gcc -m32 for a GCC build, which leaves out
   the Microsoft-named C++ functions; clang --target=i686-pc-windows-msvc
   for Windows), not with the game's flags or headers. Every function is a
   plain cdecl C function, which the game's objects call the same way
   whichever target they were built for (va_list is a plain pointer on
   32-bit x86 in both), except _chkstk and the four 64-bit helpers, which
   follow the conventions clang's code calls them with.

   A Windows build uses Microsoft's C library, which has the six Microsoft
   names and the allocation functions too; but today's library prints
   floats by its 2015 rules (exact digits, inf and nan) and its operator
   new throws on failure, so a Windows build that must behave as the
   console does needs this file's _vsnprintf, _vsnwprintf and allocation
   functions, linked as objects ahead of the C library (port/README.md,
   "Linking"), and its fopen and qsort as on every host. On Windows this
   file calls only plain C library functions (no header's form of stderr,
   no thread-local storage), so any C library's headers for 32-bit x86
   compile it the same. */

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_settings.h"

/* a character of the game's wide text */
typedef unsigned short port_wchar;

/* the processor's word for "this thread only waits" */
#if defined(__i386__) || defined(__x86_64__)
#define PORT_SPIN_PAUSE() __asm__ __volatile__("pause")
#else
#define PORT_SPIN_PAUSE() __asm__ __volatile__("yield")
#endif

/* ------------------------------------------------------------------------
   x87 control. Microsoft's _control87 takes and returns the control word in
   the C library's own encoding, not the hardware's (as Microsoft documents
   it for Windows): exception masks invalid 0x10, denormal 0x80000, divide
   by zero 0x8, overflow 0x4, underflow 0x2, inexact 0x1 (together 0x8001f,
   the game's first mask); rounding in 0x300 (0x100 down, 0x200 up, 0x300
   toward zero); precision in 0x30000 (0 for 64 bits, 0x10000 for 53, 0x20000
   for 24); infinity control 0x40000. The game's value 0x9001f is every
   exception masked with 53-bit precision, and its mask 0xfffff covers every
   field. The status flags _clearfp returns use the exception masks' bits.
   Only the x87 unit is set, as by the console's C library; the game sets
   the SSE unit itself (_mm_setcsr). */

/* the six exceptions: Microsoft's bit, and the hardware's (mask bit in the
   control word, flag bit in the status word) */
static const unsigned int port_x87_exceptions[6][2] = {
	{0x10, 0x01},    /* invalid operation */
	{0x80000, 0x02}, /* denormal operand */
	{0x08, 0x04},    /* divide by zero */
	{0x04, 0x08},    /* overflow */
	{0x02, 0x10},    /* underflow */
	{0x01, 0x20},    /* inexact result */
};

static unsigned int port_x87_exceptions_from_hardware(unsigned int bits)
{
	unsigned int result = 0;
	int i;
	for (i = 0; i < 6; i++)
		if (bits & port_x87_exceptions[i][1])
			result |= port_x87_exceptions[i][0];
	return result;
}

static unsigned int port_x87_exceptions_to_hardware(unsigned int bits)
{
	unsigned int result = 0;
	int i;
	for (i = 0; i < 6; i++)
		if (bits & port_x87_exceptions[i][0])
			result |= port_x87_exceptions[i][1];
	return result;
}

/* control word: hardware to Microsoft's encoding */
static unsigned int port_x87_control_from_hardware(unsigned int word)
{
	unsigned int result = port_x87_exceptions_from_hardware(word & 0x3f);
	result |= (word & 0xc00) >> 2; /* rounding */
	switch (word & 0x300) {        /* precision */
	case 0x000: result |= 0x20000; break;
	case 0x200: result |= 0x10000; break;
	default: break;                /* 64 bits */
	}
	if (word & 0x1000)
		result |= 0x40000;         /* infinity control */
	return result;
}

/* control word: Microsoft's encoding to hardware, keeping the reserved bits
   (bit 6 reads as 1) */
static unsigned int port_x87_control_to_hardware(unsigned int value, unsigned int old_word)
{
	unsigned int word = (old_word & ~0x1f3fu) | port_x87_exceptions_to_hardware(value);
	word |= (value & 0x300) << 2;
	switch (value & 0x30000) {
	case 0x20000: break;               /* 24 bits */
	case 0x10000: word |= 0x200; break; /* 53 bits */
	default: word |= 0x300; break;      /* 64 bits */
	}
	if (value & 0x40000)
		word |= 0x1000;
	return word;
}

#if defined(__i386__) || defined(__x86_64__)
static unsigned int port_x87_get_control(void)
{
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	return word;
}

static void port_x87_set_control(unsigned int value)
{
	unsigned short word = (unsigned short)value;
	__asm__ __volatile__("fldcw %0" : : "m"(word));
}

static unsigned int port_x87_get_status_and_clear(void)
{
	unsigned short word;
	__asm__ __volatile__("fnstsw %0\n\tfnclex" : "=m"(word));
	return word;
}
#else
/* another processor has no x87 unit: the game's C bodies round to nearest and
   carry 53 bits, which is what the game sets here, and no exception stops a
   program there. The word is kept and read back, one for each thread. */
static __thread unsigned int port_x87_word = 0x27f; /* 53 bits, all masked */
static unsigned int port_x87_get_control(void)
{
	return port_x87_word;
}

static void port_x87_set_control(unsigned int value)
{
	port_x87_word = value;
}

static unsigned int port_x87_get_status_and_clear(void)
{
	return 0;
}
#endif

unsigned int _control87(unsigned int value, unsigned int mask)
{
	unsigned int old_word = port_x87_get_control();
	unsigned int current = port_x87_control_from_hardware(old_word);
	unsigned int wanted = (current & ~mask) | (value & mask);
	if (wanted != current)
		port_x87_set_control(port_x87_control_to_hardware(wanted, old_word));
	return port_x87_control_from_hardware(port_x87_get_control());
}

unsigned int _clearfp(void)
{
	return port_x87_exceptions_from_hardware(port_x87_get_status_and_clear() & 0x3f);
}

/* ------------------------------------------------------------------------
   Case-blind compares, with the C locale's rule (only A to Z have a lower
   case), returning the difference of the first unequal pair. */

static unsigned int port_lower(unsigned int c)
{
	return c - 'A' < 26u ? c + ('a' - 'A') : c;
}

int _strnicmp(const char *a, const char *b, size_t count)
{
	for (; count; count--) {
		unsigned int ca = port_lower((unsigned char)*a++);
		unsigned int cb = port_lower((unsigned char)*b++);
		if (ca != cb || !ca)
			return (int)ca - (int)cb;
	}
	return 0;
}

int _wcsicmp(const port_wchar *a, const port_wchar *b)
{
	for (;;) {
		unsigned int ca = port_lower(*a++);
		unsigned int cb = port_lower(*b++);
		if (ca != cb || !ca)
			return (int)ca - (int)cb;
	}
}

/* ------------------------------------------------------------------------
   Standard calls whose host behaviour differs from Microsoft's in a way the
   game relies on, under the port_ names port_crt.h gives them. The rest of
   the host C names the game's objects call behave the same for the game's
   uses (port/README.md, "The host's C library", lists each).

   These and the wide calls below are for an ELF host only, where
   port_crt.h gives the game the port_ names: a Windows C library has the
   game's own names, with 16-bit wide text and Microsoft's rand. */
#if defined(__ELF__)

/* rand as Microsoft documents it: a value from 0 to 32767 (its RAND_MAX),
   the seed kept per thread, and a thread that never seeds it starts as if
   seeded with 1. The generator is the linear congruential one widely
   published for Microsoft's C library: the 32-bit state times 214013 plus
   2531011, the result its bits 16 to 30. So the game gets the console's
   sequence, 41, 18467, 6334, ... The host's rand has another generator and
   reaches 2^31 - 1. The game never seeds it (it calls no srand) and mixes
   the result with the tick count and the time into seeds of its own
   (src/transport_random.cpp and three other files), so the range is what it
   sees most. */
static __thread unsigned int port_rand_state = 1;

int port_rand(void)
{
	port_rand_state = port_rand_state * 214013u + 2531011u;
	return (int)((port_rand_state >> 16) & 0x7fff);
}

/* memcpy of a size known only when it runs (string.h sends a constant
   size to the compiler's forward copy instead): as on the console, where
   the game moves text within one buffer with it in both directions (the
   virtual keyboard's insert and backspace), overlapping blocks are copied
   as memmove copies them. */
void *port_memcpy(void *destination, const void *source, size_t count)
{
	return memmove(destination, source, count);
}

/* ------------------------------------------------------------------------
   The wide text calls, on 16-bit characters (port_crt.h names them). The
   compares return the difference of the first unequal pair, as the narrow
   ones of most C libraries do; the game tests only for 0 and the sign. */

size_t port_wcslen(const port_wchar *text)
{
	const port_wchar *end = text;
	while (*end)
		end++;
	return (size_t)(end - text);
}

/* at most count characters; the rest of the count filled with zeros */
port_wchar *port_wcsncpy(port_wchar *destination, const port_wchar *source, size_t count)
{
	size_t i = 0;
	for (; i < count && source[i]; i++)
		destination[i] = source[i];
	for (; i < count; i++)
		destination[i] = 0;
	return destination;
}

/* at most count characters of source after destination's, then a zero */
port_wchar *port_wcsncat(port_wchar *destination, const port_wchar *source, size_t count)
{
	port_wchar *end = destination + port_wcslen(destination);
	while (count-- && *source)
		*end++ = *source++;
	*end = 0;
	return destination;
}

int port_wcscmp(const port_wchar *a, const port_wchar *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return (int)*a - (int)*b;
}

int port_wcsncmp(const port_wchar *a, const port_wchar *b, size_t count)
{
	for (; count; count--, a++, b++)
		if (*a != *b || !*a)
			return (int)*a - (int)*b;
	return 0;
}

/* the first character equal to c (the terminating zero when c is 0) */
port_wchar *port_wcschr(const port_wchar *text, port_wchar c)
{
	for (;; text++) {
		if (*text == c)
			return (port_wchar *)text;
		if (!*text)
			return NULL;
	}
}

/* The wide character tests and case mapping with the C locale's rules:
   white space is tab to carriage return and the space, and only the ASCII
   letters have another case. A letter for iswalnum is any of western
   Europe's, the accented ones too (Latin-1's and Latin Extended-A's,
   without the times and the divide sign among them): Microsoft's wide
   tests go by the character's own kind in every locale, both Windows C
   libraries tried under Wine count them, and the game's virtual keyboard
   has a page of them, which its check of a name (src/screen_text_entry.cpp)
   would refuse otherwise. */
unsigned short port_towlower(unsigned short c)
{
	return (unsigned short)port_lower(c);
}

int port_iswspace(unsigned short c)
{
	return c == ' ' || (c >= 0x09 && c <= 0x0d);
}

int port_iswalnum(unsigned short c)
{
	return (c >= '0' && c <= '9') || port_lower(c) - 'a' < 26u ||
	       (c >= 0xc0 && c <= 0x17f && c != 0xd7 && c != 0xf7);
}
#endif /* ELF host */

/* ------------------------------------------------------------------------
   fopen of a console path, on every host (port_crt.h gives the game's
   fopen this name everywhere). The game opens files by the console's drive
   paths ("d:\launch.txt", src/game_loop.cpp), which no host's C library
   opens, Windows's included (its d: is another drive). The platform
   layer's runtime maps such paths to host paths (port_host_path,
   port/runtime/paths.c on an ELF host: 0 on success); when it is linked,
   every fopen of the game goes through it, and without it the name is
   opened as given (this file's own test links a stand-in that maps d:\
   to build/port/). The modes
   the game uses are "r", "rb" and "wb", read the same by both kinds of
   library but for one rule: in text mode ("r") Microsoft's library turns
   CR LF into LF and stops at a Ctrl-Z, and an ELF host's does neither. The
   game's one text-mode file is read with fscanf's "\n" directive, which
   skips any white space, CR too, and an fgets line that the game cuts at
   its first CR, LF or tab itself, so it reads the same either way (the
   runtime test reads a CR LF file the game's way). */
extern int port_host_path(const char *console_path, char *host_path, size_t size)
	__attribute__((weak));
#ifndef __ELF__
/* on Windows the runtime opens the host path by the system's own wide form
   of it, so a long path or one with a device's name in it opens too
   (port/runtime/host_windows.c, "names"); taken when it is linked */
extern FILE *port_host_fopen(const char *path, const char *mode) __attribute__((weak));
#endif

FILE *port_fopen(const char *name, const char *mode)
{
	char host_path[4096];
	if (port_host_path) {
		if (port_host_path(name, host_path, sizeof(host_path)) != 0)
			return NULL;
		name = host_path;
	}
#ifndef __ELF__
	if (port_host_fopen)
		return port_host_fopen(name, mode);
#endif
#if defined(__aarch64__) && !defined(__APPLE__) && !defined(PORT_APP)
	/* A stream stays opaque. Even so, the game must be able to give
	   the whole address back to libc. (Not on a Mac, where every stream
	   lies above 4 GB and the game is given a number for it:
	   port/macos/host/crt.c.) */
	FILE *file = fopen(name, mode);
	if ((__UINTPTR_TYPE__)file > 0xffffffffu)
	{
		fclose(file);
		return NULL;
	}
	return file;
#else
	return fopen(name, mode);
#endif
}

#ifdef __aarch64__
/* A negative offset needs sign extension to the host's long. */
int port_fseek(FILE *file, int offset, int origin)
{
	return fseek(file, offset, origin);
}
#endif

/* ------------------------------------------------------------------------
   qsort, on every host (port_crt.h gives the game's qsort this name
   everywhere). The C standard leaves the order of elements that compare
   equal to the library, and the libraries differ: this host's keeps their
   first order, a Windows C library that was tried does not, and either
   may change with a library version (port/README.md, "The sort"). Several
   of the game's sorts have equal elements and show their order to the
   player (a team's players in the lobby lists, a screen's parts that lie
   over one another), so the port sorts with one algorithm on every host.

   Up to PORT_SORT_FEW elements: the order the console leaves them in. The
   console's library is not read (libraries are replaced, never
   decompiled), but the game has a sort of its own made after it
   (src/array_sort.cpp), which takes a list of up to eight by selection: it
   looks for the element that goes last, from the front, takes a later one
   only where the compare function puts it behind (a result above 0), and
   swaps it to the end. Windows's two C libraries, as Wine has them, leave
   a list of up to eight just so too, for each kind of compare function the
   game has. Nobody has held it against a console yet.

   More elements: a stable sort, in which elements that compare equal keep
   the order they had. The console's order for those is not known. The
   game's copy halves a longer list at its middle element, and those two
   libraries do it another way; which of the two the console's library did
   cannot be told from the game.

   The algorithm is a merge sort. Runs of up to PORT_SORT_RUN elements are
   sorted by insertion; two sorted halves are merged by copying the left
   half aside and taking the left element at each step unless the compare
   function says the right one comes first (a result above 0). There the
   compare function is always called with the element that was earlier in
   the array first. So a compare function that never returns 0 decides the
   order of equal elements itself, the same way on every host: one that
   answers -1 for them keeps their order, one that answers 1 reverses it.

   A compare function that is not a consistent order (the HUD messages'
   and the screens' are not) cannot make the sort lose or repeat an
   element or write outside the array: each step either swaps two
   neighbours or copies each element of the two halves once, and every
   loop is bounded by the element counts, never by the compare function's
   answers. A host's library need not promise that.

   The merge needs room for half the array: on the stack when that is at
   most PORT_SORT_STACK bytes (the lobby's and the HUD's few elements
   always are; the size keeps this function's frame under a page, so it
   needs no stack probe), from malloc above that (the network priority
   list, up to 2,000 entries), and when malloc fails the insertion sort
   does the whole array, which needs no room and is stable too. The room
   is aligned to 16 bytes, so an element is aligned there as it is in the
   array. */

#define PORT_SORT_FEW 8
#define PORT_SORT_RUN 8
#define PORT_SORT_STACK 2048

typedef int (*port_compare)(const void *, const void *);

static void port_sort_swap(char *a, char *b, size_t size)
{
	while (size--) {
		char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

/* the console's way for a few elements: the one that goes last, to the end */
static void port_sort_few(char *base, size_t count, size_t size, port_compare compare)
{
	size_t i, last;
	for (; count > 1; count--) {
		last = 0;
		for (i = 1; i < count; i++)
			if (compare(base + i * size, base + last * size) > 0)
				last = i;
		if (last != count - 1)
			port_sort_swap(base + last * size, base + (count - 1) * size, size);
	}
}

/* insertion sort by swapping neighbours that are out of order */
static void port_sort_insertion(char *base, size_t count, size_t size, port_compare compare)
{
	size_t i, j;
	for (i = 1; i < count; i++)
		for (j = i; j > 0 && compare(base + (j - 1) * size, base + j * size) > 0; j--)
			port_sort_swap(base + (j - 1) * size, base + j * size, size);
}

/* merge sort; room holds count / 2 elements */
static void port_sort_merge(char *base, size_t count, size_t size, port_compare compare,
                            char *room)
{
	size_t half, left, right, out;
	if (count <= PORT_SORT_RUN) {
		port_sort_insertion(base, count, size, compare);
		return;
	}
	half = count / 2;
	port_sort_merge(base, half, size, compare, room);
	port_sort_merge(base + half * size, count - half, size, compare, room);
	memcpy(room, base, half * size);
	left = 0;
	right = half;
	/* out is left + (right - half): below right while the left half lasts,
	   so an element of the right half never lands on one not yet taken */
	for (out = 0; left < half && right < count; out++) {
		if (compare(room + left * size, base + right * size) > 0)
			memcpy(base + out * size, base + right++ * size, size);
		else
			memcpy(base + out * size, room + left++ * size, size);
	}
	/* the rest of the left half; the rest of the right half is in place */
	memcpy(base + out * size, room + left * size, (half - left) * size);
}

void port_qsort(void *base, size_t count, size_t size, port_compare compare)
{
	char stack_room[PORT_SORT_STACK] __attribute__((aligned(16)));
	char *room = stack_room;
	char *block = NULL;
	if (count < 2 || !size)
		return;
#ifdef PORT_APP
	/* The comparator receives interior addresses from these two ranges. */
	PORT_APP_WORD(base);
	PORT_APP_WORD((size_t)base + count * size - 1);
#endif
	if (count <= PORT_SORT_FEW) {
		port_sort_few((char *)base, count, size, compare);
		return;
	}
	if ((count / 2) * size > sizeof(stack_room)) {
		block = (char *)malloc((count / 2) * size + 16);
		if (!block) {
			port_sort_insertion((char *)base, count, size, compare);
			return;
		}
		room = (char *)(((size_t)block + 15) & ~(size_t)15);
	}
#ifdef PORT_APP
	PORT_APP_WORD(room);
	PORT_APP_WORD((size_t)room + (count / 2) * size - 1);
#endif
	port_sort_merge((char *)base, count, size, compare, room);
	free(block);
}

/* ------------------------------------------------------------------------
   Formatted print, Microsoft's way, for narrow (_vsnprintf) and wide
   (_vsnwprintf) text. The host's vsnprintf cannot stand in directly: its
   bound and result differ, and its %S, %ls and %lc read 32-bit characters.

   Bound and result: at most count characters are written. When the text is
   shorter, a zero follows and the result is its length; when it is exactly
   count long, no zero follows and the result is count; when it is longer,
   the first count characters are written, no zero, and the result is -1.

   Conversions: %s and %c take the function's own kind of text, %S and %C
   the other kind; h (narrow), l and w (wide) choose explicitly. %hs is
   narrow in both, which the game uses to put 8-bit names into 16-bit text.
   Integer sizes h, l, I32, I64 (and ll) and the I for a 32-bit size; L
   reads a double (long double is double on the console). %p prints eight
   upper-case hex digits. Integers are put out by port_put_integer
   below, by the C standard's rules; floating-point numbers by
   port_format_float, Microsoft's way. A width or a precision past
   PORT_MOST_WIDTH is taken for that. A missing string prints as (null).
   Nothing here calls the host's own print functions, so the file needs
   no C99 library (an older Windows C library has no snprintf, and reads
   %lld its own way). */

struct port_output {
	void *buffer;
	int wide;
	size_t count;
	size_t length; /* characters produced, written or not */
};

static void port_put(struct port_output *out, unsigned int c)
{
	if (out->length < out->count) {
		if (out->wide)
			((port_wchar *)out->buffer)[out->length] = (port_wchar)c;
		else
			((char *)out->buffer)[out->length] = (char)c;
	}
	out->length++;
}

static void port_pad(struct port_output *out, unsigned int c, int count)
{
	while (count-- > 0)
		port_put(out, c);
}

/* the parts of one conversion */
struct port_spec {
	char flags[8];  /* the flag characters, in order */
	int minus, zero;
	int width;      /* 0 when none */
	int precision;  /* -1 when none */
	int size;       /* 'h', 'l', 'L', '6' (64 bits) or 0 */
	unsigned int conversion;
};

static int port_has_flag(const struct port_spec *spec, char c)
{
	return strchr(spec->flags, c) != NULL;
}

/* a formatted float (narrow text) put out with a width; the zero padding
   goes after the sign, as Microsoft's does for every float, the spellings
   of infinity and NaN included */
static void port_put_float(struct port_output *out, const struct port_spec *spec, const char *text)
{
	int length = (int)strlen(text);
	int pad = spec->width > length ? spec->width - length : 0;
	if (!spec->minus && !spec->zero)
		port_pad(out, ' ', pad);
	if (text[0] == '-' || text[0] == '+' || text[0] == ' ')
		port_put(out, (unsigned char)*text++);
	if (!spec->minus && spec->zero)
		port_pad(out, '0', pad);
	while (*text)
		port_put(out, (unsigned char)*text++);
	if (spec->minus)
		port_pad(out, ' ', pad);
}

/* An integer conversion (d, i, o, u, x, X) put out, width included, by
   the C standard's rules, which are the ones the runtime took from the
   host's snprintf before (probe.py --runtime compares the two): the
   precision is the fewest digits, and a zero value with precision 0 has
   none; # puts 0x or 0X before a non-zero hex value and makes an octal
   value start with 0; + or a space go before a signed value that is not
   negative; 0 pads with zeros after the sign and prefix, unless - or a
   precision is given; - pads on the right. magnitude is the value without
   its sign. */
static void port_put_integer(struct port_output *out, const struct port_spec *spec,
                             unsigned int conversion, unsigned long long magnitude, int negative)
{
	char digits[24];
	char prefix[3];
	const char *letters = conversion == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
	unsigned int base = conversion == 'o' ? 8 : conversion == 'x' || conversion == 'X' ? 16 : 10;
	int is_signed = conversion == 'd' || conversion == 'i';
	int count = 0, zeros, spaces, prefix_length = 0;
	int i;

	for (; magnitude; magnitude /= base)
		digits[count++] = letters[magnitude % base];
	if (!count && spec->precision != 0)
		digits[count++] = '0';
	zeros = spec->precision > count ? spec->precision - count : 0;
	if (conversion == 'o' && port_has_flag(spec, '#') && !zeros &&
	    (!count || digits[count - 1] != '0'))
		zeros = 1;

	if (is_signed && negative)
		prefix[prefix_length++] = '-';
	else if (is_signed && port_has_flag(spec, '+'))
		prefix[prefix_length++] = '+';
	else if (is_signed && port_has_flag(spec, ' '))
		prefix[prefix_length++] = ' ';
	else if (base == 16 && port_has_flag(spec, '#') && count && digits[count - 1] != '0') {
		prefix[prefix_length++] = '0';
		prefix[prefix_length++] = (char)conversion;
	}

	/* what the width leaves over (a width and a precision are PORT_MOST_WIDTH
	   at most, so nothing here goes past an int) */
	spaces = spec->width - prefix_length - zeros - count;
	if (spec->zero && !spec->minus && spec->precision < 0 && spaces > 0) {
		zeros += spaces;
		spaces = 0;
	}
	if (!spec->minus)
		port_pad(out, ' ', spaces);
	for (i = 0; i < prefix_length; i++)
		port_put(out, (unsigned char)prefix[i]);
	port_pad(out, '0', zeros);
	for (i = count - 1; i >= 0; i--)
		port_put(out, (unsigned char)digits[i]);
	if (spec->minus)
		port_pad(out, ' ', spaces);
}

/* a string argument of either kind, put out with precision and width */
static void port_put_string(struct port_output *out, const struct port_spec *spec,
                            const void *text, int wide_text)
{
	static const char null_text[] = "(null)";
	size_t length = 0;
	size_t i;
	int pad;
	if (!text) {
		text = null_text;
		wide_text = 0;
	}
	while ((spec->precision < 0 || length < (size_t)spec->precision) &&
	       (wide_text ? ((const port_wchar *)text)[length] : ((const char *)text)[length]))
		length++;
	pad = spec->width > (int)length ? spec->width - (int)length : 0;
	if (!spec->minus)
		port_pad(out, spec->zero ? '0' : ' ', pad);
	for (i = 0; i < length; i++) {
		unsigned int c = wide_text ? ((const port_wchar *)text)[i]
		                           : (unsigned char)((const char *)text)[i];
		/* 16-bit text into 8-bit: the C locale has only 256 characters */
		if (!out->wide && c > 0xff)
			c = '?';
		port_put(out, c);
	}
	if (spec->minus)
		port_pad(out, ' ', pad);
}

/* ------------------------------------------------------------------------
   Floating-point conversions (%e, %E, %f, %g, %G) as Microsoft's C library
   of the console's compiler generation prints them (the library before its
   2015 rewrite; its behaviour is publicly described, and nothing here is
   taken from the console's SDK). It never prints the exact binary value:

   1. It takes the value's first 17 significant digits, rounded half up
      from the exact value (the 18th digit decides).
   2. It rounds that digit string again, half up (the next digit decides),
      to the digits the conversion asks for, and pads with zeros past the
      17th.

   So an exact half rounds away from zero (%.1f of 1.25 is 1.3, %.0f of 2.5
   is 3, where a C99 library prints 1.2 and 2), a value just short of a
   half can round up through its 17 digits (0.995 is 0.99499999999999999555
   exactly, 0.99500000000000000 in 17 digits, so %.2f prints 1.00), and
   %.20f of 0.1 is 0.10000000000000001000.

   Infinity and NaN are given a digit string of their own, with one digit
   before the point, and the same rounding then treats its letters as
   digits: 1#INF for infinity, 1#IND for the indefinite NaN (negative, no
   payload: what an invalid operation on the x87 or SSE unit produces),
   1#QNAN for any other quiet NaN and 1#SNAN for a signalling one. So %f of
   infinity is 1.#INF00, %e 1.#INF00e+000, %g 1.#INF; %.2f is 1.#J, %.3f
   (the game's %5.3f) 1.#IO and %.1f 1.$, the letter after the last one kept
   having been rounded up. The sign prints as for any number (-1.#IND00).

   The exponent has at least three digits (1.5e+001). %g drops trailing
   zeros unless # is given; # always keeps the point. A precision is capped
   at 512. The console's conversion works in extended precision and may
   differ in the 17th digit for values of very large or small magnitude;
   this one uses the exact value. */

#define PORT_FLOAT_DIGITS 17
#define PORT_MAX_PRECISION 512
#define PORT_BIG_WORDS 84   /* 2^53 * 5^1074 needs 80 32-bit words */
#define PORT_EXACT_DIGITS 800 /* and has at most 767 decimal digits */

/* a value as Microsoft's conversion sees it: sign, up to 17 significant
   digits (trailing zeros dropped) or the digit string of infinity or a NaN,
   and the number of digits before the decimal point */
struct port_float {
	int negative;
	int point;
	char digits[PORT_FLOAT_DIGITS + 1];
};

/* every decimal digit of m * 2^e (m below 2^53, not zero), by big integer
   arithmetic: for e < 0 the digits are those of m * 5^-e with the point -e
   places from the right. Writes the digits with no leading zeros; returns
   their count and sets *point to the digits before the decimal point. */
static int port_exact_digits(unsigned long long m, int e, char *digits, int *point)
{
	unsigned int big[PORT_BIG_WORDS];
	char reversed[PORT_EXACT_DIGITS + 16];
	int words = 2, count = 0, scale = 0, i;
	big[0] = (unsigned int)m;
	big[1] = (unsigned int)(m >> 32);
	if (e > 0) {
		/* shift left by e bits */
		int shift_words = e / 32, shift_bits = e % 32;
		for (i = words; i < words + shift_words + 1; i++)
			big[i] = 0;
		for (i = words - 1; i >= 0; i--) {
			unsigned long long t = (unsigned long long)big[i] << shift_bits;
			big[i + shift_words + 1] |= (unsigned int)(t >> 32);
			big[i + shift_words] = (unsigned int)t;
		}
		for (i = 0; i < shift_words; i++)
			big[i] = 0;
		words += shift_words + 1;
	} else if (e < 0) {
		/* multiply by 5^-e, at most 5^13 (below 2^32) at a time */
		int k = -e;
		scale = k;
		while (k > 0) {
			int step = k > 13 ? 13 : k;
			unsigned int factor = 1;
			unsigned long long carry = 0;
			for (i = 0; i < step; i++)
				factor *= 5;
			for (i = 0; i < words; i++) {
				unsigned long long t = (unsigned long long)big[i] * factor + carry;
				big[i] = (unsigned int)t;
				carry = t >> 32;
			}
			if (carry)
				big[words++] = (unsigned int)carry;
			k -= step;
		}
	}
	while (words > 0 && !big[words - 1])
		words--;
	/* to decimal, nine digits at a time from the low end */
	while (words > 0) {
		unsigned long long rest = 0;
		for (i = words - 1; i >= 0; i--) {
			unsigned long long t = (rest << 32) | big[i];
			big[i] = (unsigned int)(t / 1000000000u);
			rest = t % 1000000000u;
		}
		while (words > 0 && !big[words - 1])
			words--;
		for (i = 0; i < 9; i++) {
			reversed[count++] = (char)('0' + (int)(rest % 10));
			rest /= 10;
		}
	}
	while (count > 1 && reversed[count - 1] == '0')
		count--;
	for (i = 0; i < count; i++)
		digits[i] = reversed[count - 1 - i];
	digits[count] = 0;
	*point = count - scale;
	return count;
}

/* step 1: the sign, the 17 digits (or the special string) and the point */
static void port_float_digits(double value, struct port_float *f)
{
	unsigned long long bits, m;
	int exponent;
	memcpy(&bits, &value, sizeof(bits));
	f->negative = (int)(bits >> 63);
	exponent = (int)(bits >> 52) & 0x7ff;
	m = bits & 0xfffffffffffffULL;
	if (exponent == 0x7ff) {
		f->point = 1;
		if (!m)
			strcpy(f->digits, "1#INF");
		else if (f->negative && m == 0x8000000000000ULL)
			strcpy(f->digits, "1#IND");
		else if (m & 0x8000000000000ULL)
			strcpy(f->digits, "1#QNAN");
		else
			strcpy(f->digits, "1#SNAN");
		return;
	}
	if (!exponent && !m) {
		/* zero: one digit before the point, so %g has an exponent of 0 */
		f->point = 1;
		strcpy(f->digits, "0");
		return;
	}
	{
		char exact[PORT_EXACT_DIGITS + 16];
		int count, n, i;
		if (exponent)
			m |= 1ULL << 52;
		else
			exponent = 1;
		count = port_exact_digits(m, exponent - 1075, exact, &f->point);
		n = count < PORT_FLOAT_DIGITS ? count : PORT_FLOAT_DIGITS;
		memcpy(f->digits, exact, (size_t)n);
		f->digits[n] = 0;
		if (count > PORT_FLOAT_DIGITS && exact[PORT_FLOAT_DIGITS] >= '5') {
			i = PORT_FLOAT_DIGITS - 1;
			while (i >= 0 && f->digits[i] == '9')
				f->digits[i--] = '0';
			if (i < 0) {
				f->digits[0] = '1';
				f->point++;
			} else {
				f->digits[i]++;
			}
		}
		for (i = (int)strlen(f->digits) - 1; i > 0 && f->digits[i] == '0'; i--)
			f->digits[i] = 0;
	}
}

/* step 2: the first count digits (none when count <= 0), padded with zeros
   and rounded half up on the next one. A carry out of the first digit
   gives a leading 1 and one more digit before the point (*point grows).
   The letters of a special string are rounded like digits. */
static void port_round_digits(const struct port_float *f, int count, char *out, int *point)
{
	int length = (int)strlen(f->digits);
	int n = count > 0 ? count : 0;
	int i;
	out[0] = '0';
	for (i = 0; i < n; i++)
		out[1 + i] = i < length ? f->digits[i] : '0';
	out[1 + n] = 0;
	*point = f->point;
	if (count >= 0 && count < length && f->digits[count] >= '5') {
		char *p = out + n;
		while (*p == '9')
			*p-- = '0';
		(*p)++;
	}
	if (out[0] == '1')
		(*point)++;
	else
		memmove(out, out + 1, (size_t)n + 1);
}

/* the digit at a place: place 0 is the first digit, zeros outside */
static char port_digit_at(const char *digits, int place)
{
	return place >= 0 && place < (int)strlen(digits) ? digits[place] : '0';
}

/* fixed layout of rounded digits: point digits before the decimal point
   (a 0 when none), then decimals after it */
static char *port_layout_fixed(char *p, const char *digits, int point, int decimals, int force_point)
{
	int i;
	if (point > 0) {
		for (i = 0; i < point; i++)
			*p++ = port_digit_at(digits, i);
	} else {
		*p++ = '0';
	}
	if (decimals > 0 || force_point)
		*p++ = '.';
	for (i = 0; i < decimals; i++)
		*p++ = port_digit_at(digits, point + i);
	return p;
}

/* exponent layout: one digit, the point, decimals, then e+ddd */
static char *port_layout_exponent(char *p, const char *digits, int exponent, int decimals,
                                  int force_point, int upper)
{
	int i;
	*p++ = port_digit_at(digits, 0);
	if (decimals > 0 || force_point)
		*p++ = '.';
	for (i = 0; i < decimals; i++)
		*p++ = port_digit_at(digits, 1 + i);
	*p++ = upper ? 'E' : 'e';
	*p++ = exponent < 0 ? '-' : '+';
	if (exponent < 0)
		exponent = -exponent;
	*p++ = (char)('0' + exponent / 100);
	*p++ = (char)('0' + exponent / 10 % 10);
	*p++ = (char)('0' + exponent % 10);
	return p;
}

/* %g without #: drop trailing zeros of the fraction, and the point if
   nothing follows it (the exponent, if any, stays) */
static void port_crop_zeros(char *text)
{
	char *point = strchr(text, '.');
	char *end, *last;
	if (!point)
		return;
	end = point + strcspn(point, "eE");
	last = end;
	while (last > point + 1 && last[-1] == '0')
		last--;
	if (last == point + 1)
		last = point;
	memmove(last, end, strlen(end) + 1);
}

/* one float conversion, sign included, in a buffer the caller frees */
static char *port_format_float(double value, const struct port_spec *spec)
{
	struct port_float f;
	unsigned int c = spec->conversion;
	int precision = spec->precision < 0 ? 6 : spec->precision;
	int alternate = port_has_flag(spec, '#');
	int point;
	char *text, *p, *digits;
	if (precision > PORT_MAX_PRECISION)
		precision = PORT_MAX_PRECISION;
	port_float_digits(value, &f);
	/* sign, up to 309 digits before the point, the point, the precision,
	   an exponent, and the rounding's extra digit */
	text = (char *)malloc((size_t)precision * 2 + 340);
	digits = (char *)malloc((size_t)precision + 330);
	if (!text || !digits) {
		free(text);
		free(digits);
		return NULL;
	}
	p = text;
	if (f.negative)
		*p++ = '-';
	else if (port_has_flag(spec, '+'))
		*p++ = '+';
	else if (port_has_flag(spec, ' '))
		*p++ = ' ';
	if (c == 'f') {
		port_round_digits(&f, precision + f.point, digits, &point);
		p = port_layout_fixed(p, digits, point, precision, alternate);
	} else if (c == 'e' || c == 'E') {
		port_round_digits(&f, precision + 1, digits, &point);
		p = port_layout_exponent(p, digits, f.digits[0] != '0' ? point - 1 : 0, precision,
		                         alternate, c == 'E');
	} else {
		/* %g: precision significant digits; the exponent of the rounded
		   value picks the layout, as the C standard has it */
		int exponent;
		if (precision == 0)
			precision = 1;
		port_round_digits(&f, precision, digits, &point);
		exponent = point - 1;
		if (exponent < -4 || exponent >= precision)
			p = port_layout_exponent(p, digits, exponent, precision - 1, alternate, c == 'G');
		else
			p = port_layout_fixed(p, digits, point, precision - 1 - exponent, alternate);
		*p = 0;
		if (!alternate)
			port_crop_zeros(text);
		p = text + strlen(text);
	}
	*p = 0;
	free(digits);
	return text;
}

/* a width or a precision: its digits in the format from *i on, or an
   argument's value (-1 stays a precision that is not given) */
#define PORT_MOST_WIDTH 0x1000000

static int port_most_width(int value)
{
	return value > PORT_MOST_WIDTH ? PORT_MOST_WIDTH : value;
}

static unsigned int port_format_unit(const void *format, int wide, size_t i)
{
	return wide ? ((const port_wchar *)format)[i] : (unsigned char)((const char *)format)[i];
}

static int port_format_number(const void *format, int wide, size_t *i)
{
	int value = 0;
	unsigned int c;
	while ((c = port_format_unit(format, wide, *i)) >= '0' && c <= '9') {
		value = port_most_width(value * 10 + (int)(c - '0'));
		(*i)++;
	}
	return value;
}

/* The values that a text is made of. The game hands them over as a plain
   pointer to 4 bytes for each and 8 for a double or a 64-bit number, at a
   multiple of 8. That is va_list on a 32-bit processor. A 64-bit one has
   another list of its own, and there the pointer is a number of 4 bytes, as
   are the addresses among the values (not_x86/arm64.py). */
#if defined(__aarch64__)
typedef unsigned int port_values;
static void *port_value(port_values *values, unsigned int size)
{
	unsigned int at = (*values + size - 1) & -size;
	*values = at + size;
	return (void *)(size_t)at;
}
#define PORT_VALUE(values, type) (*(type *)port_value(&(values), sizeof(type)))
#define PORT_ADDRESS(values, type) ((type *)(size_t)PORT_VALUE(values, unsigned int))
#else
typedef va_list port_values;
#define PORT_VALUE(values, type) va_arg(values, type)
#define PORT_ADDRESS(values, type) va_arg(values, type *)
#endif

static int port_format(void *buffer, int wide, size_t count, const void *format, port_values arguments)
{
	struct port_output out;
	size_t i = 0;
	out.buffer = buffer;
	out.wide = wide;
	out.count = count;
	out.length = 0;
	if (!buffer)
		out.count = 0;

	for (;;) {
		struct port_spec spec;
		char *text;
		int n;
		unsigned int c = port_format_unit(format, wide, i++);
		if (!c)
			break;
		if (c != '%') {
			port_put(&out, c);
			continue;
		}

		/* flags, width, precision, size */
		memset(&spec, 0, sizeof(spec));
		spec.precision = -1;
		n = 0;
		for (;;) {
			c = port_format_unit(format, wide, i);
			if (c != '-' && c != '+' && c != ' ' && c != '#' && c != '0')
				break;
			if (n < (int)sizeof(spec.flags) - 1 && !strchr(spec.flags, (int)c))
				spec.flags[n++] = (char)c;
			i++;
		}
		if (port_format_unit(format, wide, i) == '*') {
			spec.width = PORT_VALUE(arguments, int);
			if (spec.width < 0) {
				spec.width = spec.width < -PORT_MOST_WIDTH ? PORT_MOST_WIDTH : -spec.width;
				if (n < (int)sizeof(spec.flags) - 1 && !strchr(spec.flags, '-'))
					spec.flags[n++] = '-';
			}
			spec.width = port_most_width(spec.width);
			i++;
		} else {
			spec.width = port_format_number(format, wide, &i);
		}
		if (port_format_unit(format, wide, i) == '.') {
			i++;
			if (port_format_unit(format, wide, i) == '*') {
				spec.precision = port_most_width(PORT_VALUE(arguments, int));
				i++;
			} else {
				spec.precision = port_format_number(format, wide, &i);
			}
		}
		spec.minus = port_has_flag(&spec, '-');
		spec.zero = port_has_flag(&spec, '0');
		c = port_format_unit(format, wide, i);
		if (c == 'h' || c == 'w' || c == 'L') {
			spec.size = c == 'w' ? 'l' : (int)c;
			i++;
		} else if (c == 'l') {
			i++;
			spec.size = 'l';
			if (port_format_unit(format, wide, i) == 'l') {
				spec.size = '6';
				i++;
			}
		} else if (c == 'I') {
			unsigned int d1 = port_format_unit(format, wide, i + 1);
			unsigned int d2 = d1 ? port_format_unit(format, wide, i + 2) : 0;
			if (d1 == '6' && d2 == '4') {
				spec.size = '6';
				i += 3;
			} else if (d1 == '3' && d2 == '2') {
				i += 3;
			} else {
				i++; /* a size: 32 bits */
			}
		}
		spec.conversion = c = port_format_unit(format, wide, i);
		if (!c)
			break;
		i++;

		switch (c) {
		case '%':
			port_put(&out, '%');
			break;
		case 'c':
		case 'C': {
			/* the function's own kind for %c, the other for %C */
			int wide_char = spec.size == 'h' ? 0 : spec.size == 'l' ? 1 : (c == 'c') == (wide != 0);
			unsigned int value = (unsigned int)PORT_VALUE(arguments, int);
			port_wchar one[2];
			one[0] = (port_wchar)(wide_char ? value & 0xffff : value & 0xff);
			one[1] = 0;
			spec.precision = -1;
			if (!one[0]) {
				/* a zero character is still one character */
				int pad = spec.width > 1 ? spec.width - 1 : 0;
				if (!spec.minus)
					port_pad(&out, ' ', pad);
				port_put(&out, 0);
				if (spec.minus)
					port_pad(&out, ' ', pad);
			} else {
				port_put_string(&out, &spec, one, 1);
			}
			break;
		}
		case 's':
		case 'S': {
			int wide_text = spec.size == 'h' ? 0 : spec.size == 'l' ? 1 : (c == 's') == (wide != 0);
			port_put_string(&out, &spec, PORT_ADDRESS(arguments, const void), wide_text);
			break;
		}
		case 'd':
		case 'i':
		case 'o':
		case 'u':
		case 'x':
		case 'X': {
			/* 64 bits for I64 and ll, 16 for h, 32 for any other size */
			int is_signed = c == 'd' || c == 'i';
			long long value;
			unsigned long long magnitude;
			if (spec.size == '6')
				value = PORT_VALUE(arguments, long long);
			else if (spec.size == 'h')
				value = is_signed ? (long long)(short)PORT_VALUE(arguments, int)
				                  : (long long)(unsigned short)PORT_VALUE(arguments, int);
			else
				value = is_signed ? (long long)PORT_VALUE(arguments, int)
				                  : (long long)PORT_VALUE(arguments, unsigned int);
			magnitude = is_signed && value < 0 ? 0 - (unsigned long long)value
			                                   : (unsigned long long)value;
			port_put_integer(&out, &spec, c, magnitude, is_signed && value < 0);
			break;
		}
		case 'e':
		case 'E':
		case 'f':
		case 'g':
		case 'G':
			/* Microsoft's digits and layout; the width is applied here */
			text = port_format_float(PORT_VALUE(arguments, double), &spec);
			if (text) {
				port_put_float(&out, &spec, text);
				free(text);
			}
			break;
		case 'p':
			/* eight upper-case hex digits (a %X of precision 8 unless the
			   format gives one) */
			if (spec.precision < 0)
				spec.precision = 8;
			port_put_integer(&out, &spec, 'X', (unsigned long)(size_t)PORT_ADDRESS(arguments, void), 0);
			break;
		case 'n':
			if (spec.size == 'h')
				*PORT_ADDRESS(arguments, short) = (short)out.length;
			else
				*PORT_ADDRESS(arguments, int) = (int)out.length;
			break;
		default:
			/* not a conversion: the character itself */
			port_put(&out, c);
			break;
		}
	}

	if (out.length < count) {
		port_put(&out, 0);
		return (int)out.length - 1;
	}
	if (out.length == count)
		return (int)count;
	return -1;
}

int _vsnprintf(char *buffer, size_t count, const char *format, port_values arguments)
{
	return port_format(buffer, 0, count, format, arguments);
}

int _vsnwprintf(port_wchar *buffer, size_t count, const port_wchar *format, port_values arguments)
{
	return port_format(buffer, 1, count, format, arguments);
}

#if defined(__aarch64__)
/* The host's functions of any number of values that the game calls. In 64-bit
   code its call reaches them with the values' address (not_x86/arm64.py gives
   the call the name), and the host's own would look for registers. */
int port_values_sprintf(char *buffer, const char *format, port_values values)
{
	return port_format(buffer, 0, (size_t)0x7fffffff, format, values);
}

int port_values_printf(const char *format, port_values values)
{
	size_t room = 1024;
	char *text = malloc(room);
	int length = -1;
	/* port_format says -1 as long as the text does not fit */
	while (text && (length = port_format(text, 0, room, format, values)) < 0 && room < 0x4000000) {
		free(text);
		room *= 4;
		text = malloc(room);
	}
	if (length > 0)
		length = (int)fwrite(text, 1, (size_t)length, stdout);
	free(text);
	return length;
}

/* what is read goes to addresses alone, so the values are that many
   addresses. The host's function looks at no more of them than the format
   has places for */
int port_values_fscanf(FILE *file, const char *format, port_values values)
{
	const unsigned int *at = (const unsigned int *)(size_t)values;
	void *to[8] = {0};
	int places = 0, i;
	for (i = 0; format[i]; i++)
		if (format[i] == '%' && (format[i + 1] == '%' ? !++i : format[i + 1] != '*') && places < 8)
			places++;
	for (i = 0; i < places; i++)
		to[i] = (void *)(size_t)at[i];
#ifdef PORT_APP
	/* The game's stream is a low record with a native FILE first. */
	file = *(FILE **)file;
#endif
	return fscanf(file, format, to[0], to[1], to[2], to[3], to[4], to[5], to[6], to[7]);
}
#endif

/* ------------------------------------------------------------------------
   Compiler support for the msvc targets.

   Only for an ELF host (the msvc-elf objects): a Windows build takes
   _chkstk and the 64-bit helpers from Microsoft's C library, which has
   them under the names clang's COFF code calls (one more leading
   underscore than the labels below), and _chkstk's assembler uses ELF
   directives. _purecall and the allocation functions after this part are
   built for every host: on Windows the game must get this file's
   operator new, which returns null on failure (port/README.md,
   "Linking").

   _chkstk: clang calls it at the start of a function whose frame is over 4
   KB, with the frame's size in EAX, before the function has saved anything
   (ECX and EDX may still hold its register arguments). It touches every
   page of the new frame from the top down, so the stack grows a page at a
   time, then lowers ESP by the size itself and returns; it keeps every
   register but EAX. */
#if defined(__i386__) && defined(__ELF__)
__asm__(
	".text\n"
	".globl _chkstk\n"
	".type _chkstk, @function\n"
	"_chkstk:\n"
	"\tpushl %ecx\n"
	"\tleal 8(%esp), %ecx\n"      /* the caller's ESP before the call */
	"\tsubl %eax, %ecx\n"         /* the new ESP */
	"\tmovl %esp, %eax\n"
	"1:\tsubl $0x1000, %eax\n"    /* each page above the new ESP */
	"\tcmpl %ecx, %eax\n"
	"\tjb 2f\n"
	"\ttestl %eax, (%eax)\n"
	"\tjmp 1b\n"
	"2:\ttestl %eax, (%ecx)\n"    /* and the new ESP's own */
	"\tmovl %esp, %eax\n"
	"\tmovl %ecx, %esp\n"
	"\tmovl (%eax), %ecx\n"       /* ECX back */
	"\tpushl 4(%eax)\n"           /* the return address */
	"\tret\n"
	".size _chkstk, . - _chkstk\n");
#endif

/* The 64-bit division helpers. clang's code for the msvc targets divides
   a 64-bit integer by calling one of four helpers, named as Microsoft's
   compiler names its own: _alldiv and _aulldiv (signed and unsigned
   quotient), _allrem and _aullrem (signed and unsigned remainder). Every
   other 64-bit operation (multiplication, the shifts, conversion to and
   from float and double, a quotient and remainder taken together) it does
   inline, at -O0, -O1 and -O2 alike, so Microsoft's _allmul, _allshl,
   _allshr, _aullshr and _aulldvrm are never called and are not defined
   here (port/probe.py --objects would list them).

   Each takes its dividend and then its divisor on the stack, 8 bytes each,
   takes them off itself (a standard call, ret 16) and returns its result
   in EDX:EAX. The quotient is rounded toward zero and the remainder has
   the dividend's sign, as C has them for 64-bit integers on both
   compilers (-7 % 3 is -1, 7 % -3 is 1). The host's compiler does the
   arithmetic (with its own helpers). A zero divisor stops the program
   with the host's divide error (SIGFPE on Linux).

   Each argument is read on its own into a volatile local first
   (PORT_DIVISION_READ), one load of its own 8 bytes. The game's code
   keeps its stack 4-byte aligned, as Microsoft's ABI does, and calls
   these with its arguments wherever that leaves them. -mstackrealign
   realigns this frame but not the arguments: clang (at -O1 and above,
   with -msse2) takes the two 8-byte arguments, 16 bytes together, for
   16-byte aligned and passes them on to its own helper with one aligned
   move from the caller's stack, which faults wherever the caller's
   stack is not at a 16-byte boundary (the runtime's SSE fix-up then made
   each such call's move: one a frame in the game's unoptimised build,
   134 in a 260-s level run of the optimised one). Read one by one, no compiler moves them as one block;
   port/link/game_runtime.c's PORT_GAME_READ is the same form. GCC never
   made the move. msvc_runtime_test.cpp calls each helper from a stack 4
   bytes past a boundary with no fix-up in its program. */
#define PORT_DIVISION_READ(type, name) type volatile name##_read = name
#if defined(__i386__) && defined(__ELF__)
long long __attribute__((stdcall)) port_alldiv(long long dividend, long long divisor)
	__asm__("_alldiv");
unsigned long long __attribute__((stdcall)) port_aulldiv(unsigned long long dividend,
                                                         unsigned long long divisor)
	__asm__("_aulldiv");
long long __attribute__((stdcall)) port_allrem(long long dividend, long long divisor)
	__asm__("_allrem");
unsigned long long __attribute__((stdcall)) port_aullrem(unsigned long long dividend,
                                                         unsigned long long divisor)
	__asm__("_aullrem");

long long __attribute__((stdcall)) port_alldiv(long long dividend, long long divisor)
{
	PORT_DIVISION_READ(long long, dividend);
	PORT_DIVISION_READ(long long, divisor);
	return dividend_read / divisor_read;
}

unsigned long long __attribute__((stdcall)) port_aulldiv(unsigned long long dividend,
                                                         unsigned long long divisor)
{
	PORT_DIVISION_READ(unsigned long long, dividend);
	PORT_DIVISION_READ(unsigned long long, divisor);
	return dividend_read / divisor_read;
}

long long __attribute__((stdcall)) port_allrem(long long dividend, long long divisor)
{
	PORT_DIVISION_READ(long long, dividend);
	PORT_DIVISION_READ(long long, divisor);
	return dividend_read % divisor_read;
}

unsigned long long __attribute__((stdcall)) port_aullrem(unsigned long long dividend,
                                                         unsigned long long divisor)
{
	PORT_DIVISION_READ(unsigned long long, dividend);
	PORT_DIVISION_READ(unsigned long long, divisor);
	return dividend_read % divisor_read;
}
#endif

/* A stop: the message goes to the standard error stream and the program
   ends there (abort). Through the host's stderr on an ELF host, and on
   Windows through the C library's _write to handle 2, which needs no
   header's form of stderr (msvcrt.dll and ucrtbase.dll spell it
   differently). */
#if !defined(__ELF__)
int _write(int handle, const void *data, unsigned int count);
#endif

static void port_tell(const char *message)
{
#if defined(__ELF__)
	fputs(message, stderr);
	fflush(stderr);
#else
	_write(2, message, (unsigned int)strlen(message));
#endif
}

static void port_stop(const char *message)
{
	port_tell(message);
	abort();
}

/* HALO2_PORT_RECIPROCAL=table: the game's approximate reciprocal roots come
   from compat/reciprocal.h's table and not from the processor's instruction,
   whose word differs between the makers' processors (compat/xmmintrin.h reads
   the flag at each one). Unset, the instruction runs, as on the console. */
int port_reciprocal_by_table;

__attribute__((constructor)) static void port_reciprocal_start(void)
{
	const char *wanted = getenv("HALO2_PORT_RECIPROCAL");

	port_reciprocal_by_table = wanted && !strcmp(wanted, "table");
}

/* The same two instructions where the game wrote them in an assembly block
   (compat/msvc.h has the names the game source puts there). Each routine is
   called in the instruction's place and must leave the block's registers as
   the instruction would: it keeps every register and the flags, and changes
   only the instruction's result. Without the setting it runs the instruction
   itself; the flag is tested with a jump that reads no flag and writes none.
   With the setting, the whole floating-point state is saved, the table's word
   is written into the saved copy of the result's register, and the state is
   loaded back. FROM: the argument was pushed, and the routine drops it. */
#if defined(__i386__)
#include "reciprocal.h"

/* state: what fxsave wrote, xmm0 at 160 and xmm1 at 176 */
void port_reciprocal_block(unsigned char *state, int which, unsigned from)
{
	float *xmm0 = (float *)(state + 160), *xmm1 = (float *)(state + 176);
	int lane;

	switch (which)
	{
	case 0:
		for (lane = 0; lane < 4; lane++)
			xmm0[lane] = port_reciprocal_root(xmm0[lane]);
		break;
	case 1:
		xmm0[0] = port_reciprocal_root(xmm0[0]);
		break;
	case 2:
		xmm0[0] = port_reciprocal_root(port_reciprocal_real(from));
		break;
	case 3:
		xmm1[0] = port_reciprocal(xmm0[0]);
		break;
	case 4:
		xmm0[0] = port_reciprocal(port_reciprocal_real(from));
		break;
	}
}

#define PORT_TEXT_(x) #x
#define PORT_TEXT(x) PORT_TEXT_(x)
#define PORT_NAME(name) PORT_TEXT(__USER_LABEL_PREFIX__) #name
/* INSTRUCTION is the processor's own; FROM is 4 where the argument was pushed
   (it lies at 4(%esp) when the instruction runs, and at 40(%ebp) under the
   saved flags and registers), else 0. The C function runs with an emptied
   float unit and a stack on a multiple of 16; fxrstor puts back everything. */
#define PORT_RECIPROCAL_ROUTINE(name, instruction, which, from) \
	__asm__( \
		".text\n" \
		".globl " PORT_NAME(name) "\n" \
		PORT_NAME(name) ":\n" \
		"\tpushl %ecx\n" \
		"\tmovl " PORT_NAME(port_reciprocal_by_table) ", %ecx\n" \
		"\tjecxz 2f\n" \
		"\tpopl %ecx\n" \
		"\tpushfl\n" \
		"\tpushal\n" \
		"\tmovl %esp, %ebp\n" \
		"\tsubl $528, %esp\n" \
		"\tandl $-16, %esp\n" \
		"\tfxsave (%esp)\n" \
		"\tfninit\n" \
		"\tmovl %esp, %eax\n" \
		"\tsubl $4, %esp\n" \
		"\tpushl 40(%ebp)\n" \
		"\tpushl $" #which "\n" \
		"\tpushl %eax\n" \
		"\tcld\n" \
		"\tcall " PORT_NAME(port_reciprocal_block) "\n" \
		"\taddl $16, %esp\n" \
		"\tfxrstor (%esp)\n" \
		"\tmovl %ebp, %esp\n" \
		"\tpopal\n" \
		"\tpopfl\n" \
		"\tret $" #from "\n" \
		"2:\tpopl %ecx\n" \
		"\t" instruction "\n" \
		"\tret $" #from "\n")
PORT_RECIPROCAL_ROUTINE(port_rsqrtps_xmm0, "rsqrtps %xmm0, %xmm0", 0, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0, "rsqrtss %xmm0, %xmm0", 1, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0_from, "rsqrtss 4(%esp), %xmm0", 2, 4);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm1_xmm0, "rcpss %xmm0, %xmm1", 3, 0);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm0_from, "rcpss 4(%esp), %xmm0", 4, 4);
#endif

/* __assume(0) reached: a place the game's source promises is never reached
   (port/compat/msvc.h). The game does reach some, and Microsoft's compiler,
   which leaves out the test in front of such a place, then runs one of the
   cases there; this build goes on with the statement after it. Each place
   is reported once (the first PORT_ASSUME_PLACES of them), so a run's log
   shows where the game's own code relies on what the console does there.
   HALO2_PORT_ASSUME_STOP=1 ends the program at the first one instead, for
   its call chain (port/link.py's report names it). */
#define PORT_ASSUME_PLACES 64

static const char *port_assume_files[PORT_ASSUME_PLACES];
static int port_assume_lines[PORT_ASSUME_PLACES];
static volatile int port_assume_count;
static volatile int port_assume_lock;

void port_assume_reached(const char *file, int line, const char *function)
{
	const char *wanted = port_setting("HALO2_PORT_ASSUME_STOP");
	int stop = wanted && wanted[0] && strcmp(wanted, "0") != 0;
	int i, known = 0;
	char message[700], digits[12], *p;
	unsigned int value = line > 0 ? (unsigned int)line : 0;
	while (__sync_lock_test_and_set(&port_assume_lock, 1))
		while (port_assume_lock)
			PORT_SPIN_PAUSE();
	for (i = 0; i < port_assume_count && !known; i++)
		known = port_assume_lines[i] == line && !strcmp(port_assume_files[i], file);
	if (!known && port_assume_count < PORT_ASSUME_PLACES) {
		port_assume_files[port_assume_count] = file;
		port_assume_lines[port_assume_count] = line;
		port_assume_count++;
	} else if (!known)
		known = 1; /* the list is full: not reported */
	__sync_lock_release(&port_assume_lock);
	if (known && !stop)
		return;
	p = digits + sizeof(digits) - 1;
	*p = 0;
	do
		*--p = (char)('0' + value % 10);
	while (value /= 10);
	strcpy(message, "port runtime: __assume(0) reached at ");
	strncat(message, file, 200);
	strcat(message, ":");
	strcat(message, p);
	strcat(message, " (");
	strncat(message, function ? function : "?", 120);
	strcat(message, "): the game's source says this place is never reached; the console's "
	                "code runs one of the cases here");
	strcat(message, stop ? ". Stopping (HALO2_PORT_ASSUME_STOP).\n"
	                     : ", this build goes on with the next statement\n");
	if (stop)
		port_stop(message);
	port_tell(message);
}

/* how many places have been reported. Not a game name: for the runtime's own
   test. */
int port_assume_places(void)
{
	return port_assume_count;
}

/* The reports of a build with clang's checks of two things Microsoft's
   compiler and clang do differently (port/probe.py adds them when
   HALO2_PORT_TYPE_CHECKS is set). clang's code calls the two functions below
   by the names its checks give them, with the place (file, line, column and
   the type, kept in the object's data), and then goes on as it does without
   the check. A build without the checks never calls them.

   A bool that holds neither 0 nor 1 where it is read: Microsoft's compiler
   tests a bool's whole byte, clang only its lowest bit, so an even value
   that is not 0 is true on the console and false here. Each place is
   reported once for an even value, which is the one that matters, and once
   for an odd one before it: an even value sets the place's column to all
   ones, so the next call returns at once, an odd one its highest bit.

   A function called through a pointer of another type than its own: a
   parameter the pointer calls bool is handed on as one byte here and as its
   whole 4-byte slot on the console, so a function that takes a pointer or a
   long there gets what the console gives it only from Microsoft's compiler.
   Each pair of place and function is reported once (the first
   PORT_CALL_PAIRS / 2). Most such calls are harmless (two names for one
   structure): port/probe.py --call-types reads the reports and lists the
   ones whose widths differ. */
struct port_type_place {
	const char *file;
	unsigned int line;
	volatile unsigned int column;
	const struct {
		unsigned short kind, info;
		char name[1];
	} *type;
};

#define PORT_BOOL_ODD 0x80000000u
#define PORT_CALL_PAIRS 16384

static volatile int port_bool_count, port_call_count, port_call_lock;
static struct {
	const struct port_type_place *place;
	unsigned long function;
} port_call_pairs[PORT_CALL_PAIRS];

void __ubsan_handle_load_invalid_value(struct port_type_place *place, unsigned long value);
void __ubsan_handle_function_type_mismatch(struct port_type_place *place, unsigned long function);

/* "port runtime: WHAT at FILE:LINE" into message (at least 300 bytes) */
static void port_place_text(char *message, const char *what, const struct port_type_place *place)
{
	char digits[12], *p = digits + sizeof(digits) - 1;
	unsigned int line = place->line;
	*p = 0;
	do
		*--p = (char)('0' + line % 10);
	while (line /= 10);
	strcpy(message, "port runtime: ");
	strcat(message, what);
	strcat(message, " at ");
	strncat(message, place->file ? place->file : "?", 200);
	strcat(message, ":");
	strcat(message, p);
}

static void port_hex_text(char *message, unsigned long value, int digits)
{
	char *p = message + strlen(message);
	*p++ = '0';
	*p++ = 'x';
	while (digits--)
		*p++ = "0123456789abcdef"[(value >> (4 * digits)) & 15];
	*p = 0;
}

void __ubsan_handle_load_invalid_value(struct port_type_place *place, unsigned long value)
{
	char message[400];
	if (place->column == ~0u || (value & 1 && place->column & PORT_BOOL_ODD))
		return;
	if (value & 1 ? __sync_fetch_and_or(&place->column, PORT_BOOL_ODD) & PORT_BOOL_ODD
	              : __sync_lock_test_and_set(&place->column, ~0u) == ~0u)
		return;
	__sync_fetch_and_add(&port_bool_count, 1);
	port_place_text(message, "bool read", place);
	strcat(message, " holds ");
	port_hex_text(message, value & 255, 2);
	strcat(message, value & 1 ? ": true on the console and here\n"
	                          : ": true on the console, false here (clang reads the lowest bit)\n");
	port_tell(message);
}

void __ubsan_handle_function_type_mismatch(struct port_type_place *place, unsigned long function)
{
	char message[900];
	unsigned int slot = (unsigned int)((((unsigned long)place >> 4) * 31 + (function >> 4)) % PORT_CALL_PAIRS);
	int known = 0;
	while (__sync_lock_test_and_set(&port_call_lock, 1))
		while (port_call_lock)
			PORT_SPIN_PAUSE();
	while (port_call_pairs[slot].place && !known) {
		known = port_call_pairs[slot].place == place && port_call_pairs[slot].function == function;
		slot = (slot + 1) % PORT_CALL_PAIRS;
	}
	if (!known && port_call_count >= PORT_CALL_PAIRS / 2)
		known = 1; /* the table is full: not reported */
	if (!known) {
		port_call_pairs[slot].place = place;
		port_call_pairs[slot].function = function;
		port_call_count++;
	}
	__sync_lock_release(&port_call_lock);
	if (known)
		return;
	port_place_text(message, "call", place);
	strcat(message, " of ");
	port_hex_text(message, function, 8);
	strcat(message, " through ");
	strncat(message, place->type ? place->type->name : "?", 500);
	strcat(message, "\n");
	port_tell(message);
}

/* A float converted to an integer that cannot hold it
   (HALO2_PORT_TYPE_CHECKS=float). The console converts in two ways: a file
   built for SSE with the processor's conversion to 32 bits, as clang does
   everywhere, and any other through a call that converts on the x87 unit
   to 64 bits, of which the caller keeps the low ones. The two agree while
   the value fits 32 bits, which leaves a negative one for an unsigned
   integer, and one too large for a byte or a word, the same. Past that the
   processor's gives 0x80000000 and the call the low bits of the 64-bit
   value, or 0 when that does not fit either: a NaN or an infinity is 0
   there and -2147483648 here. clang's check speaks up for every value the
   type cannot hold; this reports only one the two ways differ for, each
   place once, and the program goes on. An integer of 64 bits is left out:
   the console converts to it one way. */
struct port_cast_type {
	unsigned short kind, info; /* a float: its bits; an integer: twice their logarithm, plus 1 when signed */
	char name[1];
};

struct port_cast_place {
	struct port_type_place at; /* its type is the float's */
	const struct port_cast_type *to;
};

static volatile int port_cast_count;

static int port_print(char *text, size_t size, const char *format, ...)
{
	va_list arguments;
	int length;
	va_start(arguments, format);
#if defined(__aarch64__)
	length = vsnprintf(text, size, format, arguments);
#else
	length = port_format(text, 0, size - 1, format, arguments);
#endif
	va_end(arguments);
	text[size - 1] = 0;
	return length;
}

void __ubsan_handle_float_cast_overflow(struct port_cast_place *place, unsigned long value);

void __ubsan_handle_float_cast_overflow(struct port_cast_place *place, unsigned long value)
{
	char message[500];
	int width = 1 << (place->to->info >> 1), exponent;
	unsigned int console = 0, here = 0x80000000u, mask = width < 32 ? (1u << width) - 1 : ~0u;
	unsigned long long bits;
	double number;
	if (place->at.column == ~0u || width > 32)
		return;
	/* a float comes in the argument itself, a double by its address */
	if (((const struct port_cast_type *)place->at.type)->info == 32) {
		float single;
		memcpy(&single, &value, sizeof(single));
		number = single;
	} else {
		memcpy(&number, (const void *)(size_t)value, sizeof(number));
	}
	if (number > -2147483649.0 && number < (place->to->info == 10 ? 4294967296.0 : 2147483648.0))
		return; /* it fits 32 bits (10: an unsigned integer of 32) */
	/* the low bits of the 64-bit value, from the double's own bits */
	memcpy(&bits, &number, sizeof(bits));
	exponent = (int)(bits >> 52 & 0x7ff) - 1075;
	if (exponent < 11) {
		unsigned long long whole = (bits & 0xfffffffffffffULL) | 1ULL << 52;
		whole = exponent < 0 ? whole >> -exponent : whole << exponent;
		console = (unsigned int)(bits >> 63 ? 0 - whole : whole);
	}
	if (!((console ^ here) & mask) || __sync_lock_test_and_set(&place->at.column, ~0u) == ~0u)
		return;
	__sync_fetch_and_add(&port_cast_count, 1);
	port_place_text(message, "float to integer", &place->at);
	port_print(message + strlen(message), 200, " of %.9g to %d bits: 0x%x in the console's x87 code, 0x%x here\n",
	           number, width, console & mask, here & mask);
	port_tell(message);
}

/* how many reports of bools, of calls and of floats have been made. Not
   game names: for the runtime's own test. */
int port_bool_places(void)
{
	return port_bool_count;
}

int port_call_types(void)
{
	return port_call_count;
}

int port_cast_places(void)
{
	return port_cast_count;
}

/* The third check, of a function's stack frame. clang's code for the msvc
   targets keeps a copy of the first name, mixed with the stack pointer, just
   above the function's own variables and hands it to the second, in ECX,
   before the function returns. Where another value comes back, something
   wrote past the function's variables: a callee that stores 4 bytes through
   the address of a 2-byte variable, for one, which on the console still lies
   inside the variable's own stack slot. What lies above (saved registers and
   the return address) may be gone, so the program ends here; the report
   gives an address inside the function. */
unsigned long __security_cookie = 0x9d2c5681ul;
void __attribute__((fastcall)) __security_check_cookie(unsigned long value);

void __attribute__((fastcall)) __security_check_cookie(unsigned long value)
{
	char message[200];
	if (value == __security_cookie)
		return;
	strcpy(message, "port runtime: a write past the variables of the function at ");
	port_hex_text(message, (unsigned long)__builtin_return_address(0), 8);
	strcat(message, ": its stack frame held ");
	port_hex_text(message, value, 8);
	strcat(message, " in place of ");
	port_hex_text(message, __security_cookie, 8);
	strcat(message, "\n");
	port_stop(message);
}

/* exp2, for a Windows build: clang makes a call of it out of a power of
   two that the source writes as pow or powf (the port's own C files do),
   and the older of the two Windows C libraries has none. So it is the
   power the source asked for: the base is read when it runs, or clang
   would turn this one into a call of exp2 too. An ELF host's library has
   its own. */
#if !defined(__ELF__)
double pow(double base, double power);
double exp2(double power);

double exp2(double power)
{
	volatile double two = 2.0;
	return pow(two, power);
}
#endif

/* _purecall: a pure virtual function's slot; reaching it is a bug in the
   program, so it stops there. */
int _purecall(void)
{
	port_stop("pure virtual function called\n");
	return 0;
}

/* The C++ allocation functions under the names the msvc targets give them:
   operator new and operator delete, and their array forms. As on the
   console, a failed allocation returns null (the port compiles the game
   with clang's -fcheck-new, so a new-expression tests for it before it
   constructs, as the console's code does). A GCC or Itanium-ABI build gets
   these from the host's C++ library under its own names; GCC's assembler
   cannot take these names, so only clang builds them.

   The blocks come from the C library's malloc, and each one operator new
   hands out is noted in a table until operator delete takes it back, so
   operator delete can tell a block of its own from any other address. The
   game keeps most of its objects in pools of its own, and an object in a
   pool has to be released to its pool. When such an object's deleting
   destructor reaches operator delete instead (a class in the game's
   source that lacks the release its retail class has), the C library's
   free would take an address inside a pool for a heap block: it may stop
   with a message of its own, or damage the heap and let the program fail
   much later. So operator delete refuses any address operator new did not
   return (a block released twice is one too, the second time): it says
   which address, and where the call came from, and stops the program at
   the cause. The address of the call is the return address
   in the game's code, which port/link.py's map names.

   The table is an open-addressing hash table of the blocks' addresses
   (linear probing; an entry is removed by moving the later entries of its
   run back, so no slot is left marked), at most half full. A spin lock
   guards it: the game allocates from several threads, and each use is a
   few instructions. The blocks themselves are malloc's own, at malloc's
   addresses, so the game's sizes and alignments are what they were. A
   block the table cannot note (no memory for a larger table) is not
   handed out: operator new returns null. */
#if defined(__clang__)
void *port_operator_new(size_t size) __asm__("??2@YAPAXI@Z");
void *port_operator_new_array(size_t size) __asm__("??_U@YAPAXI@Z");
void port_operator_delete(void *block) __asm__("??3@YAXPAX@Z");
void port_operator_delete_array(void *block) __asm__("??_V@YAXPAX@Z");

#define PORT_HEAP_FIRST_BITS 10 /* the table's first size: 1,024 slots */

static void **port_heap_table;         /* 1 << port_heap_bits slots; 0 is an empty one */
static unsigned int port_heap_bits;    /* 0 before the first block */
static size_t port_heap_blocks;        /* the blocks noted */
static volatile int port_heap_lock;

static void port_heap_enter(void)
{
	while (__sync_lock_test_and_set(&port_heap_lock, 1))
		while (port_heap_lock)
			PORT_SPIN_PAUSE();
}

static void port_heap_leave(void)
{
	__sync_lock_release(&port_heap_lock);
}

/* a block's first slot: the top bits of its address times a large odd
   number (blocks are 8 or 16 bytes apart at least) */
static size_t port_heap_home(const void *block, unsigned int bits)
{
	return (size_t)(((unsigned int)(size_t)block >> 3) * 2654435761u) >> (32 - bits);
}

/* puts a block into a table; 0 when it was there already */
static int port_heap_put(void **table, unsigned int bits, void *block)
{
	size_t mask = ((size_t)1 << bits) - 1;
	size_t i = port_heap_home(block, bits);
	while (table[i] && table[i] != block)
		i = (i + 1) & mask;
	if (table[i])
		return 0;
	table[i] = block;
	return 1;
}

/* notes a block; 0 when the table cannot grow (the lock is held) */
static int port_heap_note(void *block)
{
	if (!port_heap_bits || (port_heap_blocks + 1) * 2 > ((size_t)1 << port_heap_bits)) {
		unsigned int bits = port_heap_bits ? port_heap_bits + 1 : PORT_HEAP_FIRST_BITS;
		void **table = bits < 32 ? (void **)calloc((size_t)1 << bits, sizeof(void *)) : NULL;
		size_t i;
		if (!table)
			return 0;
		for (i = 0; port_heap_bits && i < ((size_t)1 << port_heap_bits); i++)
			if (port_heap_table[i])
				port_heap_put(table, bits, port_heap_table[i]);
		free(port_heap_table);
		port_heap_table = table;
		port_heap_bits = bits;
	}
	/* a block that is still noted went back to the C library past operator
	   delete, and was handed out again: counted once, or the table would
	   grow with each such block until none could be noted */
	port_heap_blocks += port_heap_put(port_heap_table, port_heap_bits, block);
	return 1;
}

/* the slot that holds a block, or -1 (the lock is held) */
static long port_heap_find(const void *block)
{
	size_t mask, i;
	if (!port_heap_bits || !block)
		return -1;
	mask = ((size_t)1 << port_heap_bits) - 1;
	for (i = port_heap_home(block, port_heap_bits); port_heap_table[i]; i = (i + 1) & mask)
		if (port_heap_table[i] == block)
			return (long)i;
	return -1;
}

/* takes a block out; 0 when it was not noted (the lock is held) */
static int port_heap_forget(const void *block)
{
	size_t mask = ((size_t)1 << port_heap_bits) - 1;
	long found = port_heap_find(block);
	size_t i, j;
	if (found < 0)
		return 0;
	/* move back each later entry of the run that may sit at the freed slot:
	   one whose own first slot is not after the freed slot on the way to
	   where it is now */
	i = j = (size_t)found;
	for (;;) {
		size_t home;
		j = (j + 1) & mask;
		if (!port_heap_table[j])
			break;
		home = port_heap_home(port_heap_table[j], port_heap_bits);
		if (i <= j ? (i < home && home <= j) : (i < home || home <= j))
			continue;
		port_heap_table[i] = port_heap_table[j];
		i = j;
	}
	port_heap_table[i] = NULL;
	port_heap_blocks--;
	return 1;
}

#ifdef __APPLE__
/* the game hands back 4 bytes of an address in the window; the table has the whole (port/macos) */
#include "../macos/pass/guest_bias.h"
#define PORT_HEAP_WHOLE(block) \
	((block) && !((unsigned long long)(size_t)(block) >> 32) \
		? (void *)(size_t)(GUEST_BIAS | (unsigned long long)(size_t)(block)) : (void *)(block))
#else
#define PORT_HEAP_WHOLE(block) ((void *)(block))
#endif

/* 1 when operator new handed this address out and operator delete has not
   taken it back. Not a game name: for the runtime's own test, and for port
   code that wants to ask before it releases something. */
int port_operator_new_owns(const void *block)
{
	int owns;
	port_heap_enter();
	owns = port_heap_find(PORT_HEAP_WHOLE(block)) >= 0;
	port_heap_leave();
	return owns;
}

/* how many blocks the table holds: for the runtime's own test */
size_t port_operator_new_blocks(void)
{
	size_t blocks;
	port_heap_enter();
	blocks = port_heap_blocks;
	port_heap_leave();
	return blocks;
}

static void *port_heap_allocate(size_t size)
{
	void *block = malloc(size ? size : 1);
	if (block) {
		int noted;
		port_heap_enter();
		noted = port_heap_note(block);
		port_heap_leave();
		if (!noted) {
			free(block);
			block = NULL;
		}
	}
	return block;
}

/* eight hex digits */
static char *port_stop_hex(char *p, unsigned long value)
{
	int shift;
	for (shift = 28; shift >= 0; shift -= 4)
		*p++ = "0123456789ABCDEF"[(value >> shift) & 15];
	return p;
}

static void port_heap_release(void *block, const char *name, void *caller)
{
	int noted;
	if (!block)
		return;
	block = PORT_HEAP_WHOLE(block);
	port_heap_enter();
	noted = port_heap_forget(block);
	port_heap_leave();
	if (!noted) {
		char message[256];
		char *p = message;
		strcpy(p, "port runtime: ");
		strcat(p, name);
		strcat(p, " of 0x");
		p = port_stop_hex(p + strlen(p), (unsigned long)(size_t)block);
		strcpy(p, ", called from 0x");
		p = port_stop_hex(p + strlen(p), (unsigned long)(size_t)caller);
		strcpy(p, ": operator new did not return this address, or it was released "
		          "before (an object in a pool must be released to its pool). "
		          "Stopping.\n");
		port_stop(message);
	}
	free(block);
}

void *port_operator_new(size_t size)
{
	return port_heap_allocate(size);
}

void *port_operator_new_array(size_t size)
{
	return port_heap_allocate(size);
}

void port_operator_delete(void *block)
{
	port_heap_release(block, "operator delete", __builtin_return_address(0));
}

void port_operator_delete_array(void *block)
{
	port_heap_release(block, "operator delete[]", __builtin_return_address(0));
}
#endif

/* GCC's build defines none of the four. The game's objects name the
   Itanium forms of new and delete there (_Znwj, _ZdlPv and the array
   ones), which the host's C++ library gives (port/link/game_runtime.c
   pairs the nothrow new with the plain delete), so this file keeps no
   table of its own. The port's own code that releases a block the game
   allocated uses the game's own function in a Linux-named link, GCC's or
   clang's linux target's: port/library/pages.c names the host's operator
   delete there, port/link.py writes a jump from any Microsoft name the
   port's code calls to the function the game's objects call for it, and
   a Microsoft-named definition of the port's that no game object names
   (clang's four above) steps aside there (port/link/README.md, "Linux
   names (the bridge)"). GCC gets none of the four names here: with that
   bridge they would be a second way to the same functions. */
