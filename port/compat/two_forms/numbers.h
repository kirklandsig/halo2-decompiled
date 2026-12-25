/* port/compat/two_forms/numbers.h: what each test here shares. A test includes the game's own source file first and
   then this, and calls the game's function on made-up input in port_test(). Every number that comes out goes to the
   standard output, where two_forms_test.py reads it. */

extern "C" int __cdecl write(int, void const *, unsigned int);

/* a number, the part it belongs to ('a' or 'b') and, if it is known, the console's */
struct s_port_number
{
	long part, known, console, value;
};
static s_port_number port_numbers[0x1000];
static int port_count;

static void port_flush(void)
{
	write(1, port_numbers, port_count * sizeof(s_port_number));
	port_count = 0;
}

static void port_put(char part, bool known, long console, long value)
{
	s_port_number &number = port_numbers[port_count++];
	number.part = part;
	number.known = known;
	number.console = console;
	number.value = value;
	if (port_count == sizeof(port_numbers) / sizeof(*port_numbers))
		port_flush();
}

static long port_bits(real value)
{
	union { real as_real; long as_long; } both;
	both.as_real = value;
	return both.as_long;
}

/* the game's random step, and its result as a real in [0, 1] */
static unsigned long port_seed = 271;
static unsigned long port_step(void)
{
	return port_seed = port_seed * 1664525 + 1013904223;
}
static real port_draw(void)
{
	return (real)(port_step() >> 16) * (1.0f / 65535.0f);
}
static real port_between(real low, real high)
{
	return low + (high - low) * port_draw();
}

/* what a function leaves unset holds whatever was on the stack: other words before each call */
static void __attribute__((noinline)) port_dirty(long word)
{
	long volatile room[0x300];
	for (int i = 0; i < 0x300; i++)
		room[i] = word;
}

static void port_test(void);

extern "C" int __cdecl main(void)
{
	port_test();
	port_flush();
	return 0;
}
