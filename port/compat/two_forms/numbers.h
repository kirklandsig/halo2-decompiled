/* Each test includes a game file and defines port_test below this header.
   port_put sends results to two_forms_test.py in batches of four-word records.
   Each record holds the part letter, whether the console result is known,
   the console result and the result of this build. */

extern "C" int __cdecl write(int, void const *, unsigned int);
extern "C" void __cdecl exit(int);

struct s_port_number
{
	long part, known, console, value;
};
static s_port_number port_numbers[0x1000];
static int port_count;

static void port_flush(void)
{
	const char *next = (const char *)port_numbers;
	unsigned int left = port_count * sizeof(s_port_number);
	while (left)
	{
		int written = write(1, next, left);
		if (written <= 0)
			exit(1);
		next += written;
		left -= written;
	}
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

/* Vary the stack contents so an unset result is less likely to pass by chance. */
static void __attribute__((noinline)) port_dirty(long word)
{
	long volatile room[0x300];
	for (int i = 0; i < (int)(sizeof(room) / sizeof(*room)); i++)
		room[i] = word;
}

static void port_test(void);

extern "C" int __cdecl main(void)
{
	port_test();
	port_flush();
	return 0;
}
