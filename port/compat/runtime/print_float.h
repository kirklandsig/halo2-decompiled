/* Microsoft-style %e, %f and %g for print.h. Round half up twice,
   first to 17 significant digits and then to the requested precision.
   Even the letters in a NaN or infinity pass through the second round. */

#define PORT_FLOAT_DIGITS 17
#define PORT_MAX_PRECISION 512
#define PORT_BIG_WORDS 84   /* 2^53 * 5^1074 needs 80 32-bit words */
#define PORT_EXACT_DIGITS 800 /* and has at most 767 decimal digits */

/* Point counts digits before the decimal point. The digit string
   omits trailing zeros and can also hold an infinity or NaN. */
struct port_float {
	int negative;
	int point;
	char digits[PORT_FLOAT_DIGITS + 1];
};

/* For a negative exponent, multiply by five for each division by
   two and move the decimal point left by the same number of places. */
static int port_exact_digits(unsigned long long significand, int exponent, char *digits, int *point)
{
	unsigned int big[PORT_BIG_WORDS];
	char reversed[PORT_EXACT_DIGITS + 16];
	int words = 2, count = 0, scale = 0, i;
	big[0] = (unsigned int)significand;
	big[1] = (unsigned int)(significand >> 32);
	if (exponent > 0) {
		int shift_words = exponent / 32, shift_bits = exponent % 32;
		for (i = words; i < words + shift_words + 1; i++)
			big[i] = 0;
		for (i = words - 1; i >= 0; i--) {
			unsigned long long value = (unsigned long long)big[i] << shift_bits;
			big[i + shift_words + 1] |= (unsigned int)(value >> 32);
			big[i + shift_words] = (unsigned int)value;
		}
		for (i = 0; i < shift_words; i++)
			big[i] = 0;
		words += shift_words + 1;
	} else if (exponent < 0) {
		/* 5^13 is the largest power that fits in one word. */
		int remaining = -exponent;
		scale = remaining;
		while (remaining > 0) {
			int step = remaining > 13 ? 13 : remaining;
			unsigned int factor = 1;
			unsigned long long carry = 0;
			for (i = 0; i < step; i++)
				factor *= 5;
			for (i = 0; i < words; i++) {
				unsigned long long value = (unsigned long long)big[i] * factor + carry;
				big[i] = (unsigned int)value;
				carry = value >> 32;
			}
			if (carry)
				big[words++] = (unsigned int)carry;
			remaining -= step;
		}
	}
	while (words > 0 && !big[words - 1])
		words--;
	/* to decimal, nine digits at a time from the low end */
	while (words > 0) {
		unsigned long long remainder = 0;
		for (i = words - 1; i >= 0; i--) {
			unsigned long long value = (remainder << 32) | big[i];
			big[i] = (unsigned int)(value / 1000000000u);
			remainder = value % 1000000000u;
		}
		while (words > 0 && !big[words - 1])
			words--;
		for (i = 0; i < 9; i++) {
			reversed[count++] = (char)('0' + (int)(remainder % 10));
			remainder /= 10;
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

/* Split the double before rounding so NaNs retain their sign and kind. */
static void port_float_digits(double value, struct port_float *number)
{
	unsigned long long bits, significand;
	int exponent;
	memcpy(&bits, &value, sizeof(bits));
	number->negative = (int)(bits >> 63);
	exponent = (int)(bits >> 52) & 0x7ff;
	significand = bits & 0xfffffffffffffULL;
	if (exponent == 0x7ff) {
		number->point = 1;
		if (!significand)
			strcpy(number->digits, "1#INF");
		else if (number->negative && significand == 0x8000000000000ULL)
			strcpy(number->digits, "1#IND");
		else if (significand & 0x8000000000000ULL)
			strcpy(number->digits, "1#QNAN");
		else
			strcpy(number->digits, "1#SNAN");
		return;
	}
	if (!exponent && !significand) {
		/* zero: one digit before the point, so %g has an exponent of 0 */
		number->point = 1;
		strcpy(number->digits, "0");
		return;
	}
	{
		char exact[PORT_EXACT_DIGITS + 16];
		int count, kept, i;
		if (exponent)
			significand |= 1ULL << 52;
		else
			exponent = 1;
		count = port_exact_digits(significand, exponent - (1023 + 52), exact, &number->point);
		kept = count < PORT_FLOAT_DIGITS ? count : PORT_FLOAT_DIGITS;
		memcpy(number->digits, exact, (size_t)kept);
		number->digits[kept] = 0;
		if (count > PORT_FLOAT_DIGITS && exact[PORT_FLOAT_DIGITS] >= '5') {
			i = PORT_FLOAT_DIGITS - 1;
			while (i >= 0 && number->digits[i] == '9')
				number->digits[i--] = '0';
			if (i < 0) {
				number->digits[0] = '1';
				number->point++;
			} else {
				number->digits[i]++;
			}
		}
		for (i = (int)strlen(number->digits) - 1; i > 0 && number->digits[i] == '0'; i--)
			number->digits[i] = 0;
	}
}

/* Leave a leading zero for a carry. Keep it and move the decimal
   point if rounding turns it into a one. */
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

/* The exponent always has a sign and three digits. */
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

/* The caller frees the result after applying field padding. */
static char *port_format_float(double value, const struct port_spec *spec)
{
	struct port_float number;
	unsigned int conversion = spec->conversion;
	int precision = spec->precision < 0 ? 6 : spec->precision;
	int alternate = port_has_flag(spec, '#');
	int point;
	char *text, *p, *digits;
	if (precision > PORT_MAX_PRECISION)
		precision = PORT_MAX_PRECISION;
	port_float_digits(value, &number);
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
		p = port_layout_exponent(p, digits, number.digits[0] != '0' ? point - 1 : 0, precision,
		                         alternate, conversion == 'E');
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
		*p = 0;
		if (!alternate)
			port_crop_zeros(text);
		p = text + strlen(text);
	}
	*p = 0;
	free(digits);
	return text;
}
