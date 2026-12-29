/* Report failed assumptions and compiler checks at their game source
   locations. Start at port_assume_reached for __assume(0). The three
   __ubsan_handle_ functions check invalid bool values, indirect calls
   through the wrong type and overflowing float conversions.
   Suppress repeat reports while the game runs. HALO2_PORT_ASSUME_STOP=1
   stops on a failed assumption. __security_check_cookie stops immediately
   on a failed stack check because the return address may be damaged.
   Part of msvc_runtime.c. */
#define PORT_ASSUME_PLACES 64

static const char *port_assume_files[PORT_ASSUME_PLACES];
static int port_assume_lines[PORT_ASSUME_PLACES];
static volatile int port_assume_count;
static volatile int port_assume_lock;

static char *port_line_number(char *end, unsigned int line)
{
	*--end = 0;
	do
		*--end = (char)('0' + line % 10);
	while (line /= 10);
	return end;
}

/* "port runtime: WHAT at FILE:LINE" into message (at least 300 bytes) */
static void port_place_text(char *message, const char *what, const char *file, unsigned int line)
{
	char digits[12];
	strcpy(message, "port runtime: ");
	strcat(message, what);
	strcat(message, " at ");
	strncat(message, file ? file : "?", 200);
	strcat(message, ":");
	strcat(message, port_line_number(digits + sizeof(digits), line));
}

void port_assume_reached(const char *file, int line, const char *function)
{
	const char *wanted = port_setting("HALO2_PORT_ASSUME_STOP");
	int stop = wanted && wanted[0] && strcmp(wanted, "0") != 0;
	int i, suppress = 0;
	char message[700];
	unsigned int value = line > 0 ? (unsigned int)line : 0;
	port_spin_lock(&port_assume_lock);
	for (i = 0; i < port_assume_count && !suppress; i++)
		suppress = port_assume_lines[i] == line && !strcmp(port_assume_files[i], file);
	if (!suppress && port_assume_count < PORT_ASSUME_PLACES) {
		port_assume_files[port_assume_count] = file;
		port_assume_lines[port_assume_count] = line;
		port_assume_count++;
	} else if (!suppress)
		suppress = 1; /* Suppress new locations when full. */
	__sync_lock_release(&port_assume_lock);
	if (suppress && !stop)
		return;
	port_place_text(message, "__assume(0) reached", file, value);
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

int port_assume_places(void)
{
	return port_assume_count;
}

/* Clang passes each check its source location and type. Use the
   column as a marker for checks reported once per location. */
struct port_type_description {
	unsigned short kind, info; /* Float width in bits, or twice log2(integer width) plus the sign bit. */
	char name[1];
};

struct port_type_place {
	const char *file;
	unsigned int line;
	volatile unsigned int column;
	const struct port_type_description *type;
};

#define PORT_REPORT_DONE (~0u)
#define PORT_BOOL_ODD 0x80000000u
#define PORT_CALL_PAIRS 16384

static volatile int port_bool_count, port_call_count, port_call_lock;
static struct {
	const struct port_type_place *place;
	unsigned long function;
} port_call_pairs[PORT_CALL_PAIRS];

void __ubsan_handle_load_invalid_value(struct port_type_place *place, unsigned long value);
void __ubsan_handle_function_type_mismatch(struct port_type_place *place, unsigned long function);

static void port_hex_text(char *message, unsigned long value, int digits)
{
	char *p = message + strlen(message);
	*p++ = '0';
	*p++ = 'x';
	while (digits--)
		*p++ = "0123456789abcdef"[(value >> (4 * digits)) & 15];
	*p = 0;
}

/* Reports an invalid bool read at its source location. After an odd byte it reports again for an even one.
   Clang may test the lowest bit alone and does so without optimization, making an even nonzero byte
   false here where the console reads it as true.
   The first test only reads the marker. It spares the locked write where nothing is left to report.
   The second test decides. */
void __ubsan_handle_load_invalid_value(struct port_type_place *place, unsigned long value)
{
	char message[400];
	if (place->column == PORT_REPORT_DONE || (value & 1 && place->column & PORT_BOOL_ODD))
		return;
	if (value & 1 ? __sync_fetch_and_or(&place->column, PORT_BOOL_ODD) & PORT_BOOL_ODD
	              : __sync_lock_test_and_set(&place->column, PORT_REPORT_DONE) == PORT_REPORT_DONE)
		return;
	__sync_fetch_and_add(&port_bool_count, 1);
	port_place_text(message, "bool read", place->file, place->line);
	strcat(message, " holds ");
	port_hex_text(message, value & 255, 2);
	strcat(message, value & 1 ? ": true on the console and here\n"
	                          : ": true on the console, false where clang tests the lowest bit alone\n");
	port_tell(message);
}

/* Report each call site and target pair once. Stop adding pairs when
   the table is half full so the search always finds an empty slot. */
void __ubsan_handle_function_type_mismatch(struct port_type_place *place, unsigned long function)
{
	char message[900];
	unsigned int slot = (unsigned int)((((unsigned long)place >> 4) * 31 + (function >> 4)) % PORT_CALL_PAIRS);
	int suppress = 0;
	port_spin_lock(&port_call_lock);
	while (port_call_pairs[slot].place && !suppress) {
		suppress = port_call_pairs[slot].place == place && port_call_pairs[slot].function == function;
		slot = (slot + 1) % PORT_CALL_PAIRS;
	}
	if (!suppress && port_call_count >= PORT_CALL_PAIRS / 2)
		suppress = 1; /* Keep the load at or below half. */
	if (!suppress) {
		port_call_pairs[slot].place = place;
		port_call_pairs[slot].function = function;
		port_call_count++;
	}
	__sync_lock_release(&port_call_lock);
	if (suppress)
		return;
	port_place_text(message, "call", place->file, place->line);
	strcat(message, " of ");
	port_hex_text(message, function, 8);
	strcat(message, " through ");
	strncat(message, place->type ? place->type->name : "?", 500);
	strcat(message, "\n");
	port_tell(message);
}

struct port_cast_place {
	struct port_type_place at; /* its type is the float's */
	const struct port_type_description *to;
};

static volatile int port_cast_count;

static void port_print(char *text, size_t size, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
#if defined(__aarch64__)
	vsnprintf(text, size, format, arguments);
#else
	port_format(text, 0, size - 1, format, arguments);
#endif
	va_end(arguments);
	text[size - 1] = 0;
}

void __ubsan_handle_float_cast_overflow(struct port_cast_place *place, unsigned long value);

/* Report only conversions where the low bits of the console's 64-bit
   x87 result differ from the 32-bit instruction's overflow value. */
void __ubsan_handle_float_cast_overflow(struct port_cast_place *place, unsigned long value)
{
	char message[500];
	enum { signed_64_value_bits = 63, unsigned_32_info = 10 };
	int width = 1 << (place->to->info >> 1), significand_shift;
	const unsigned int overflow_value = 0x80000000u;
	const unsigned int mask = width < 32 ? (1u << width) - 1 : ~0u;
	unsigned int x87_low_word = 0;
	unsigned long long bits;
	double number;
	if (place->at.column == PORT_REPORT_DONE || width > 32)
		return;
	/* a float comes in the argument itself, a double by its address */
	if (place->at.type->info == 32) {
		float single;
		memcpy(&single, &value, sizeof(single));
		number = single;
	} else {
		memcpy(&number, (const void *)(size_t)value, sizeof(number));
	}
	if (number > -2147483649.0 && number < (place->to->info == unsigned_32_info ? 4294967296.0 : 2147483648.0))
		return; /* it fits 32 bits */
	/* The integer significand includes the leading 1 above the fraction.
	   At magnitude 2^63 or more the x87 result has zero low bits, as it does for NaNs. */
	memcpy(&bits, &number, sizeof(bits));
	significand_shift = (int)(bits >> PORT_DOUBLE_FRACTION_BITS & PORT_DOUBLE_EXPONENT_MASK)
		- PORT_DOUBLE_EXPONENT_BIAS - PORT_DOUBLE_FRACTION_BITS;
	if (significand_shift < signed_64_value_bits - PORT_DOUBLE_FRACTION_BITS) {
		unsigned long long whole = (bits & PORT_DOUBLE_FRACTION_MASK) | PORT_DOUBLE_LEADING_BIT;
		whole = significand_shift < 0 ? whole >> -significand_shift : whole << significand_shift;
		x87_low_word = (unsigned int)(bits >> 63 ? 0 - whole : whole);
	}
	if (!((x87_low_word ^ overflow_value) & mask) ||
	    __sync_lock_test_and_set(&place->at.column, PORT_REPORT_DONE) == PORT_REPORT_DONE)
		return;
	__sync_fetch_and_add(&port_cast_count, 1);
	port_place_text(message, "float to integer", place->at.file, place->at.line);
	port_print(message + strlen(message), 200, " of %.9g to %d bits: 0x%x in the console's x87 code, 0x%x here\n",
	           number, width, x87_low_word & mask, overflow_value & mask);
	port_tell(message);
}

int port_bool_reports(void)
{
	return port_bool_count;
}

int port_call_reports(void)
{
	return port_call_count;
}

int port_cast_reports(void)
{
	return port_cast_count;
}

/* __security_check_cookie stops the program if value is not __security_cookie.
   A function built with the stack check passes the word just above its
   locals here before returning. */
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
