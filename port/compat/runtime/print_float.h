/* Format %e, %f and %g for print.h using Microsoft's rounding rules.
   Start at port_format_float. For finite numbers, port_float_digits
   rounds half up to 17 significant digits. Then port_round_digits
   rounds half up to the requested precision, capped at 512.
   For %g and %G, zero precision means one significant digit.
   Even the letters in a NaN or infinity pass through the second round. */

/* The float conversion checks in checks.h read the same binary64 fields. */
#define PORT_DOUBLE_FRACTION_BITS 52
#define PORT_DOUBLE_EXPONENT_BIAS 1023
#define PORT_DOUBLE_EXPONENT_MASK 0x7ff
#define PORT_DOUBLE_LEADING_BIT (1ULL << PORT_DOUBLE_FRACTION_BITS)
#define PORT_DOUBLE_FRACTION_MASK (PORT_DOUBLE_LEADING_BIT - 1)

#define PORT_FLOAT_DIGITS 17
#define PORT_MAX_PRECISION 512
/* A finite double has at most 309 whole digits. Allow for a carry,
   a sign, a decimal point and a terminator. Exponential notation is
   shorter than this bound even with its five exponent characters. */
#define PORT_FLOAT_ROOM (309 + PORT_MAX_PRECISION + 4)
#define PORT_BIG_WORDS 84   /* 2^53 * 5^1074 needs 80 32-bit words */
#define PORT_EXACT_DIGITS 800 /* 767 digits, padded to 774 in groups of nine, plus a terminator */

/* point locates the decimal point relative to the first digit.
   For 0.001953125, digits is "1953125" and point is -2. The string omits trailing
   zeros and can also hold an infinity or NaN. */
struct port_float {
	int negative;
	int point;
	char digits[PORT_FLOAT_DIGITS + 1];
};

/* Shifts the integer in big left by bits places.
   The integer occupies count words, least significant first.
   port_big_shift, port_big_multiply and port_big_divide each update big in place
   and return the new word count. A shift or a product can add words at the end,
   so big needs room for them. */
static int port_big_shift(unsigned int *big, int count, int bits)
{
	const int whole = bits / 32, rest = bits % 32;
	int i;
	for (i = count; i <= count + whole; i++)
		big[i] = 0;
	for (i = count - 1; i >= 0; i--) {
		unsigned long long value = (unsigned long long)big[i] << rest;
		big[i + whole + 1] |= (unsigned int)(value >> 32);
		big[i + whole] = (unsigned int)value;
	}
	for (i = 0; i < whole; i++)
		big[i] = 0;
	return count + whole + 1;
}

static int port_big_multiply(unsigned int *big, int count, unsigned int factor)
{
	unsigned long long carry = 0;
	int i;
	for (i = 0; i < count; i++) {
		unsigned long long value = (unsigned long long)big[i] * factor + carry;
		big[i] = (unsigned int)value;
		carry = value >> 32;
	}
	if (carry)
		big[count++] = (unsigned int)carry;
	return count;
}

static int port_big_divide(unsigned int *big, int count, unsigned int divisor, unsigned int *remainder)
{
	unsigned long long rest = 0;
	int i;
	for (i = count - 1; i >= 0; i--) {
		unsigned long long value = (rest << 32) | big[i];
		big[i] = (unsigned int)(value / divisor);
		rest = value % divisor;
	}
	*remainder = (unsigned int)rest;
	while (count > 0 && !big[count - 1])
		count--;
	return count;
}

/* Write the exact decimal digits of significand * 2^exponent, set *point
   and return the digit count. For each division by two, multiply by five
   and move the decimal point one place left. */
static int port_exact_digits(unsigned long long significand, int exponent, char *digits, int *point)
{
	unsigned int big[PORT_BIG_WORDS], digit_group;
	char reversed[PORT_EXACT_DIGITS];
	int words = 2, count = 0, fives, i;
	big[0] = (unsigned int)significand;
	big[1] = (unsigned int)(significand >> 32);
	if (exponent > 0)
		words = port_big_shift(big, words, exponent);
	/* 5^13 is the largest power that fits in one word. */
	for (fives = -exponent; fives >= 13; fives -= 13)
		words = port_big_multiply(big, words, 1220703125u);
	for (; fives > 0; fives--)
		words = port_big_multiply(big, words, 5);
	/* to decimal, nine digits at a time from the low end */
	while (words > 0) {
		words = port_big_divide(big, words, 1000000000u, &digit_group);
		for (i = 0; i < 9; i++) {
			reversed[count++] = (char)('0' + (int)(digit_group % 10));
			digit_group /= 10;
		}
	}
	while (count > 1 && reversed[count - 1] == '0')
		count--;
	for (i = 0; i < count; i++)
		digits[i] = reversed[count - 1 - i];
	digits[count] = 0;
	*point = exponent < 0 ? count + exponent : count;
	return count;
}

/* The library's texts for a number whose exponent bits are all set. */
static const char *port_not_finite(int negative, unsigned long long significand)
{
	const unsigned long long quiet = 1ULL << (PORT_DOUBLE_FRACTION_BITS - 1);
	if (!significand)
		return "1#INF";
	if (negative && significand == quiet)
		return "1#IND";
	return significand & quiet ? "1#QNAN" : "1#SNAN";
}

/* Rounds count exact digits to at most 17. A carry runs through the nines
   and can move the decimal point, so the zeros at the end go afterwards. */
static void port_first_rounding(const char *exact, int count, struct port_float *number)
{
	char *digits = number->digits;
	const int kept = count < PORT_FLOAT_DIGITS ? count : PORT_FLOAT_DIGITS;
	int i;
	memcpy(digits, exact, (size_t)kept);
	digits[kept] = 0;
	if (count > PORT_FLOAT_DIGITS && exact[PORT_FLOAT_DIGITS] >= '5') {
		i = PORT_FLOAT_DIGITS - 1;
		while (i >= 0 && digits[i] == '9')
			digits[i--] = '0';
		if (i < 0) {
			digits[0] = '1';
			number->point++;
		} else {
			digits[i]++;
		}
	}
	for (i = kept - 1; i > 0 && digits[i] == '0'; i--)
		digits[i] = 0;
}

/* Set number to the sign of value, its first 17 significant digits rounded
   half up and the position of its decimal point. An infinity or NaN gets its
   text in place of the digits. The fields come from the bits of the double,
   so NaNs retain their sign and kind. */
static void port_float_digits(double value, struct port_float *number)
{
	char exact[PORT_EXACT_DIGITS];
	unsigned long long bits, significand;
	int exponent, count;
	memcpy(&bits, &value, sizeof(bits));
	number->negative = (int)(bits >> 63);
	exponent = (int)(bits >> PORT_DOUBLE_FRACTION_BITS) & PORT_DOUBLE_EXPONENT_MASK;
	significand = bits & PORT_DOUBLE_FRACTION_MASK;
	number->point = 1;
	if (exponent == PORT_DOUBLE_EXPONENT_MASK) {
		strcpy(number->digits, port_not_finite(number->negative, significand));
		return;
	}
	if (!exponent && !significand) {
		/* one digit before the point, so %g has an exponent of 0 */
		strcpy(number->digits, "0");
		return;
	}
	/* Normal numbers have an implicit leading 1. Subnormals use
	   the smallest normal exponent without that leading bit. */
	if (exponent)
		significand |= PORT_DOUBLE_LEADING_BIT;
	else
		exponent = 1;
	count = port_exact_digits(significand, exponent - PORT_DOUBLE_EXPONENT_BIAS - PORT_DOUBLE_FRACTION_BITS,
	                          exact, &number->point);
	port_first_rounding(exact, count, number);
}

/* Write number to out, rounded to count significant digits and padded with
   zeros as needed, and set *point to its decimal point. A carry can add a digit
   in front and move the decimal point. Reserve space for a leading zero and
   a terminator. For a nonnegative count, out needs room for count + 2 characters.
   A negative count puts the rounding position before the first digit and leaves
   out empty, but out still needs room for two characters. */
static void port_round_digits(const struct port_float *number, int count, char *out, int *point)
{
	int length = (int)strlen(number->digits);
	int kept = count > 0 ? count : 0;
	int i;
	out[0] = '0';
	for (i = 0; i < kept; i++)
		out[1 + i] = i < length ? number->digits[i] : '0';
	out[1 + kept] = 0;
	*point = number->point;
	/* Compare letters by character code too. For example, %.2f rounds
	   "1#INF" to "1.#J" because 'N' rounds 'I' up. */
	if (count >= 0 && count < length && number->digits[count] >= '5') {
		char *p = out + kept;
		while (*p == '9')
			*p-- = '0';
		(*p)++;
	}
	if (out[0] == '1')
		(*point)++;
	else
		memmove(out, out + 1, (size_t)kept + 1);
}

/* the digit at a place: place 0 is the first digit, zeros outside */
static char port_digit_at(const char *digits, int place)
{
	return place >= 0 && place < (int)strlen(digits) ? digits[place] : '0';
}

/* Write the digits with the point at the given position and return the next write position. */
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

/* Write the number in exponential notation and return the next
   write position. The exponent always has a sign and three digits. */
static char *port_layout_exponent(char *p, const char *digits, int exponent, int decimals,
                                  int force_point, int upper)
{
	p = port_layout_fixed(p, digits, 1, decimals, force_point);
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

/* Round and write one floating-point argument in the requested format.
   Keep this function out of line so formats without floats do not
   put these buffers on the stack. */
static __attribute__((noinline)) void port_format_float(struct port_output *out, double value,
                                                        const struct port_spec *spec)
{
	struct port_float number;
	unsigned int conversion = spec->conversion;
	int precision = spec->precision < 0 ? 6 : spec->precision;
	int alternate = port_has_flag(spec, '#');
	int point;
	char text[PORT_FLOAT_ROOM], digits[PORT_FLOAT_ROOM];
	char *p = text;
	if (precision > PORT_MAX_PRECISION)
		precision = PORT_MAX_PRECISION;
	port_float_digits(value, &number);
	if (number.negative)
		*p++ = '-';
	else if (port_has_flag(spec, '+'))
		*p++ = '+';
	else if (port_has_flag(spec, ' '))
		*p++ = ' ';
	if (conversion == 'f') {
		port_round_digits(&number, precision + number.point, digits, &point);
		p = port_layout_fixed(p, digits, point, precision, alternate);
	} else if (conversion == 'e' || conversion == 'E') {
		port_round_digits(&number, precision + 1, digits, &point);
		p = port_layout_exponent(p, digits, point - 1, precision, alternate, conversion == 'E');
	} else {
		/* For %g the rounded exponent picks the layout. */
		int exponent;
		if (precision == 0)
			precision = 1;
		port_round_digits(&number, precision, digits, &point);
		exponent = point - 1;
		if (exponent < -4 || exponent >= precision)
			p = port_layout_exponent(p, digits, exponent, precision - 1, alternate, conversion == 'G');
		else
			p = port_layout_fixed(p, digits, point, precision - 1 - exponent, alternate);
	}
	*p = 0;
	if ((conversion == 'g' || conversion == 'G') && !alternate)
		port_crop_zeros(text);
	port_put_float(out, spec, text);
}
