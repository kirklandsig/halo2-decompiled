/* Each walk chooses actions from its seed and keeps the last 16 steps
   for a failure report. Step 0 opens the window. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#define TRAIL 16
static unsigned seed;
static int every_step, step_number;
static char trail[TRAIL][120];

/* Save the step for a failure report and print it now in verbose mode. */
static void did(const char *form, ...) __attribute__((format(printf, 1, 2)));
static void did(const char *form, ...)
{
	va_list words;
	va_start(words, form);
	vsnprintf(trail[step_number % TRAIL], sizeof(trail[0]), form, words);
	va_end(words);
	if (every_step)
		printf("%d %s\n", step_number, trail[step_number % TRAIL]);
}

static int pick(int n)
{
	return (int)(rand_r(&seed) % (unsigned)n);
}

static void print_trail(void)
{
	int i;
	for (i = step_number >= TRAIL ? step_number - TRAIL + 1 : 0; i <= step_number; i++)
		printf("  %d %s\n", i, trail[i % TRAIL]);
}
