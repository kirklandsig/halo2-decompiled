/* port/compat/msvc_runtime.c: the port's C runtime for an ELF host (Linux):
   the definitions behind the C library names that port/compat declares and
   the host's C library lacks or reads differently.

   - The six Microsoft names the game calls: _control87 and _clearfp (x87
     control), _vsnprintf and _vsnwprintf (formatted print into a bounded
     buffer), _strnicmp and _wcsicmp (case-blind compares).
   - The wide (16-bit) text calls, under the port_ names port_crt.h gives
     them: the game's text is 16 bits a character and the host's wcslen and
     kin read 32.
   - What clang's code for the msvc targets calls by itself: _chkstk (the
     stack probe of a frame over 4 KB), _purecall (a call through a pure
     virtual function's slot) and the C++ allocation functions under
     Microsoft's names. port/probe.py --objects lists them.

   It is host code: compile it for the host's own 32-bit ABI (clang
   --target=i686-linux-gnu, or gcc -m32 for a GCC build, which leaves out
   the Microsoft-named C++ functions), not with the game's flags or headers. Every
   function is a plain cdecl C function, which the game's objects call the
   same way whichever target they were built for (va_list is a plain pointer
   on 32-bit x86 in both). A Windows build uses Microsoft's C library, which
   has all of these, and does not need this file. */

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* a character of the game's wide text */
typedef unsigned short port_wchar;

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
#error "the port's runtime controls the x87 unit, which only x86 has"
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
   letters and digits are the ASCII ones, white space is tab to carriage
   return and the space. */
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
	return (c >= '0' && c <= '9') || port_lower(c) - 'a' < 26u;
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
   upper-case hex digits. Numbers are formatted by the host's snprintf, then
   given Microsoft's three-digit exponent (1.5e+001). A missing string
   prints as (null). Not reproduced: Microsoft's spelling of infinity and
   NaN (the host's inf and nan are printed). */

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
	int width;      /* -1 when none */
	int precision;  /* -1 when none */
	int size;       /* 'h', 'l', 'L', '6' (64 bits) or 0 */
	unsigned int conversion;
};

static int port_has_flag(const struct port_spec *spec, char c)
{
	return strchr(spec->flags, c) != NULL;
}

/* a narrow string of the host's formatting, put out with a width:
   Microsoft's three-digit exponent first, then the padding */
static void port_put_number(struct port_output *out, const struct port_spec *spec,
                            const char *text, int is_float)
{
	char fixed[512];
	size_t length = strlen(text);
	int pad;
	size_t i;
	if (is_float && length + 1 < sizeof(fixed)) {
		const char *e = strpbrk(text, "eE");
		if (e && (e[1] == '+' || e[1] == '-') && e[2] && e[3] && !e[4]) {
			size_t head = (size_t)(e - text) + 2;
			memcpy(fixed, text, head);
			fixed[head] = '0';
			memcpy(fixed + head + 1, e + 2, 3);
			text = fixed;
			length++;
		}
	}
	pad = spec->width > (int)length ? spec->width - (int)length : 0;
	if (spec->minus) {
		for (i = 0; i < length; i++)
			port_put(out, (unsigned char)text[i]);
		port_pad(out, ' ', pad);
	} else if (spec->zero && is_float && (text[0] == '-' || text[0] == '+' || text[0] == ' ' ||
	                                      (text[0] >= '0' && text[0] <= '9'))) {
		i = 0;
		if (text[0] == '-' || text[0] == '+' || text[0] == ' ')
			port_put(out, (unsigned char)text[i++]);
		port_pad(out, '0', pad);
		for (; i < length; i++)
			port_put(out, (unsigned char)text[i]);
	} else {
		port_pad(out, ' ', pad);
		for (i = 0; i < length; i++)
			port_put(out, (unsigned char)text[i]);
	}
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

static unsigned int port_format_unit(const void *format, int wide, size_t i)
{
	return wide ? ((const port_wchar *)format)[i] : (unsigned char)((const char *)format)[i];
}

static int port_format(void *buffer, int wide, size_t count, const void *format, va_list arguments)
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
		char host[64];
		char number[512];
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
		spec.width = -1;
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
			spec.width = va_arg(arguments, int);
			if (spec.width < 0) {
				spec.width = -spec.width;
				if (n < (int)sizeof(spec.flags) - 1 && !strchr(spec.flags, '-'))
					spec.flags[n++] = '-';
			}
			i++;
		} else {
			for (c = port_format_unit(format, wide, i); c >= '0' && c <= '9';
			     c = port_format_unit(format, wide, ++i))
				spec.width = (spec.width < 0 ? 0 : spec.width * 10) + (int)(c - '0');
		}
		if (port_format_unit(format, wide, i) == '.') {
			i++;
			spec.precision = 0;
			if (port_format_unit(format, wide, i) == '*') {
				spec.precision = va_arg(arguments, int);
				i++;
			} else {
				for (c = port_format_unit(format, wide, i); c >= '0' && c <= '9';
				     c = port_format_unit(format, wide, ++i))
					spec.precision = spec.precision * 10 + (int)(c - '0');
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

		/* the host's own conversion, without the size, for numbers */
		n = snprintf(host, sizeof(host), "%%%s", spec.flags);
		if (spec.width >= 0 && !(c == 'e' || c == 'E' || c == 'f' || c == 'g' || c == 'G'))
			n += snprintf(host + n, sizeof(host) - n, "%d", spec.width);
		if (spec.precision >= 0)
			n += snprintf(host + n, sizeof(host) - n, ".%d", spec.precision);

		switch (c) {
		case '%':
			port_put(&out, '%');
			break;
		case 'c':
		case 'C': {
			/* the function's own kind for %c, the other for %C */
			int wide_char = spec.size == 'h' ? 0 : spec.size == 'l' ? 1 : (c == 'c') == (wide != 0);
			unsigned int value = (unsigned int)va_arg(arguments, int);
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
			port_put_string(&out, &spec, va_arg(arguments, const void *), wide_text);
			break;
		}
		case 'd':
		case 'i':
		case 'o':
		case 'u':
		case 'x':
		case 'X':
			if (spec.size == '6') {
				snprintf(host + n, sizeof(host) - n, "ll%c", (int)c);
				snprintf(number, sizeof(number), host, va_arg(arguments, long long));
			} else {
				snprintf(host + n, sizeof(host) - n, "%s%c", spec.size == 'h' ? "h" : "", (int)c);
				snprintf(number, sizeof(number), host, va_arg(arguments, int));
			}
			port_put_number(&out, &spec, number, 0);
			break;
		case 'e':
		case 'E':
		case 'f':
		case 'g':
		case 'G': {
			/* formatted without the width, which port_put_number applies
			   after lengthening the exponent */
			double value = va_arg(arguments, double);
			int length;
			snprintf(host + n, sizeof(host) - n, "%c", (int)c);
			length = snprintf(number, sizeof(number), host, value);
			text = number;
			if (length >= (int)sizeof(number)) {
				text = (char *)malloc((size_t)length + 1);
				if (!text)
					break;
				snprintf(text, (size_t)length + 1, host, value);
			}
			port_put_number(&out, &spec, text, 1);
			if (text != number)
				free(text);
			break;
		}
		case 'p':
			/* eight upper-case hex digits, as an unsigned number */
			snprintf(host + n, sizeof(host) - n, spec.precision >= 0 ? "lX" : ".8lX");
			snprintf(number, sizeof(number), host,
			         (unsigned long)(size_t)va_arg(arguments, void *));
			port_put_number(&out, &spec, number, 0);
			break;
		case 'n':
			if (spec.size == 'h')
				*va_arg(arguments, short *) = (short)out.length;
			else
				*va_arg(arguments, int *) = (int)out.length;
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

int _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments)
{
	return port_format(buffer, 0, count, format, arguments);
}

int _vsnwprintf(port_wchar *buffer, size_t count, const port_wchar *format, va_list arguments)
{
	return port_format(buffer, 1, count, format, arguments);
}

/* ------------------------------------------------------------------------
   Compiler support for the msvc targets.

   _chkstk: clang calls it at the start of a function whose frame is over 4
   KB, with the frame's size in EAX, before the function has saved anything
   (ECX and EDX may still hold its register arguments). It touches every
   page of the new frame from the top down, so the stack grows a page at a
   time, then lowers ESP by the size itself and returns; it keeps every
   register but EAX. */
#if defined(__i386__)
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

/* _purecall: a pure virtual function's slot; reaching it is a bug in the
   program, so it stops there. */
int _purecall(void)
{
	fputs("pure virtual function called\n", stderr);
	abort();
	return 0;
}

/* The C++ allocation functions under the names the msvc targets give them:
   operator new and operator delete, and their array forms. As on the
   console, a failed allocation returns null (the port compiles the game
   with clang's -fcheck-new, so a new-expression tests for it before it
   constructs, as the console's code does). A GCC or Itanium-ABI build gets
   these from the host's C++ library under its own names; GCC's assembler
   cannot take these names, so only clang builds them. */
#if defined(__clang__)
void *port_operator_new(size_t size) __asm__("??2@YAPAXI@Z");
void *port_operator_new_array(size_t size) __asm__("??_U@YAPAXI@Z");
void port_operator_delete(void *block) __asm__("??3@YAXPAX@Z");
void port_operator_delete_array(void *block) __asm__("??_V@YAXPAX@Z");

void *port_operator_new(size_t size)
{
	return malloc(size ? size : 1);
}

void *port_operator_new_array(size_t size)
{
	return malloc(size ? size : 1);
}

void port_operator_delete(void *block)
{
	free(block);
}

void port_operator_delete_array(void *block)
{
	free(block);
}
#endif

