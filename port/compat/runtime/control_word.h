/* Translate between Microsoft's floating-point control word and the
   x87 registers. _clearfp uses the same exception bits as _control87.
   Rounding is in bits 0xc00 of the x87 word and 0x300 of Microsoft's.
   Precision is in 0x300 and 0x30000, infinity control in 0x1000 and 0x40000.
   The game sets the SSE control word separately.
   Part of msvc_runtime.c. */

/* Microsoft and hardware bits for each exception. */
static const struct { unsigned int microsoft, hardware; } port_x87_exceptions[] = {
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
	size_t i;
	for (i = 0; i < sizeof(port_x87_exceptions) / sizeof(port_x87_exceptions[0]); i++)
		if (bits & port_x87_exceptions[i].hardware)
			result |= port_x87_exceptions[i].microsoft;
	return result;
}

static unsigned int port_x87_exceptions_to_hardware(unsigned int bits)
{
	unsigned int result = 0;
	size_t i;
	for (i = 0; i < sizeof(port_x87_exceptions) / sizeof(port_x87_exceptions[0]); i++)
		if (bits & port_x87_exceptions[i].microsoft)
			result |= port_x87_exceptions[i].hardware;
	return result;
}

static unsigned int port_x87_control_from_hardware(unsigned int word)
{
	unsigned int result = port_x87_exceptions_from_hardware(word & 0x3f);
	result |= (word & 0xc00) >> 2; /* rounding */
	switch (word & 0x300) {        /* precision: 0x000 is 24 bits, 0x200 is 53 */
	case 0x000: result |= 0x20000; break;
	case 0x200: result |= 0x10000; break;
	default: break;                /* 64 bits */
	}
	if (word & 0x1000)
		result |= 0x40000;         /* infinity control */
	return result;
}

/* Convert Microsoft's control value to an x87 control word.
   Keep the reserved bits from old_word, including bit 6 which reads as one. */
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
/* On ARM keep a readable control word per thread. The arithmetic
   already uses the precision and rounding the game requests. */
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

/* Replace the bits selected by mask and return the resulting Microsoft
   control word. A zero mask reads it without changing it. */
unsigned int _control87(unsigned int value, unsigned int mask)
{
	unsigned int old_word = port_x87_get_control();
	unsigned int current = port_x87_control_from_hardware(old_word);
	unsigned int wanted = (current & ~mask) | (value & mask);
	if (wanted != current)
		port_x87_set_control(port_x87_control_to_hardware(wanted, old_word));
	return port_x87_control_from_hardware(port_x87_get_control());
}

/* Clear the x87 exceptions and return their previous flags in Microsoft's
   layout. The ARM implementation always returns zero. */
unsigned int _clearfp(void)
{
	return port_x87_exceptions_from_hardware(port_x87_get_status_and_clear() & 0x3f);
}
