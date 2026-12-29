/* Counts each function's calls per picture on the main loop thread for update_rate_test.py.
   Groups pictures by game type and update count to show how calls vary with updates. During play it varies
   the game's assumed display rate to change the update count.
   The test uses LD_PRELOAD to load this library into a 32-bit Linux program built with -finstrument-functions.
   It builds the hooks with integer registers only because they run inside game functions. */

#define _DEFAULT_SOURCE
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define PICTURES_PER_SAMPLE 200
#define PICTURES_PER_RATE 32
#define FUNCTIONS 24000
enum { KIND_NONE, KIND_CAMPAIGN, KIND_MULTIPLAYER, KIND_MENUS, KINDS };
enum { GAME_MODE_BYTE = 8 }; /* s_current_game::game_mode in include/main/globals.h */
#define UPDATES 4 /* updates in one picture, with three or more in the last group */

/* The driver supplies code bounds and addresses of the frame and tick
   functions. The optional game and clock addresses point to the current
   game pointer and the display rate in Hz. */
static unsigned long text_from, text_size, pass, tick, game, clock_place;
static unsigned short *numbers; /* a function's number by its address, 0 while it has none */
static unsigned long places[FUNCTIONS];
static unsigned function_count;
/* For this picture, now holds call counts and touched lists the functions called. */
static unsigned now[FUNCTIONS], touched[FUNCTIONS], touched_count, updates;

/* Totals for completed pictures.
   calls counts invocations. seen counts pictures with at least one invocation. */
static unsigned long pictures[KINDS][UPDATES], completed_pictures;
static unsigned long calls[FUNCTIONS][KINDS][UPDATES], seen[FUNCTIONS][KINDS][UPDATES];
/* Only the main loop's thread enters pass. Other threads never touch the counts. */
static __thread int in_loop __attribute__((tls_model("initial-exec")));
static char file[PATH_MAX], work[PATH_MAX];

/* Read the first number in an environment variable, or the second if part is nonzero.
   HALO2_RATE_TEXT supplies the start and exclusive end of the code range. */
static unsigned long number(char const *name, int part)
{
	char *text = getenv(name), *end;
	if (!text)
		return 0;
	unsigned long value = strtoul(text, &end, 0);
	return part ? strtoul(end, NULL, 0) : value;
}

__attribute__((constructor)) static void begin(void)
{
	char const *name = getenv("HALO2_RATE_FILE");
	if (!name)
		return;
	if (strlen(name) > sizeof(work) - sizeof(".new"))
	{
		fputs("Update rate output path is too long.\n", stderr);
		return;
	}
	pass = number("HALO2_RATE_PASS", 0);
	tick = number("HALO2_RATE_TICK", 0);
	game = number("HALO2_RATE_GAME", 0);
	clock_place = number("HALO2_RATE_CLOCK", 0);
	text_from = number("HALO2_RATE_TEXT", 0);
	text_size = number("HALO2_RATE_TEXT", 1) - text_from;
	if (!text_size || text_size > ULONG_MAX / sizeof(*numbers))
	{
		fputs("Invalid code range for the update rate counter.\n", stderr);
		return;
	}
	strcpy(file, name);
	strcat(strcpy(work, name), ".new");
	numbers = mmap(NULL, text_size * sizeof(*numbers), PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (numbers == MAP_FAILED)
	{
		perror("Cannot allocate the update rate counters");
		numbers = NULL;
	}
}

static void write_counts(void)
{
	FILE *out = fopen(work, "w");
	if (!out)
	{
		perror("Cannot open the update rate file");
		return;
	}
	for (int k = 0; k < KINDS; k++)
		for (int u = 0; u < UPDATES; u++)
			if (pictures[k][u])
				fprintf(out, "pictures %d %d %lu\n", k, u, pictures[k][u]);
	for (unsigned i = 1; i <= function_count; i++)
		for (int k = 0; k < KINDS; k++)
			for (int u = 0; u < UPDATES; u++)
				if (calls[i][k][u])
					fprintf(out, "%lx %d %d %lu %lu\n", places[i], k, u, calls[i][k][u], seen[i][k][u]);
	/* Keep the last complete sample if the disk fills during a write or close. */
	int failed = ferror(out);
	if (fclose(out) || failed || rename(work, file))
	{
		fputs("Cannot save the update rate counts.\n", stderr);
		remove(work);
	}
}

static void picture_done(void)
{
	unsigned kind = KIND_NONE, u = updates < UPDATES ? updates : UPDATES - 1;
	unsigned long options = game ? *(unsigned long *)game : 0;
	/* The remainder groups mode 4 with no game and mode 5 with campaign. */
	if (options)
		kind = *(unsigned long *)(options + GAME_MODE_BYTE) % KINDS;
	pictures[kind][u]++;
	for (unsigned i = 0; i < touched_count; i++)
	{
		unsigned f = touched[i];
		calls[f][kind][u] += now[f];
		seen[f][kind][u]++;
		now[f] = 0;
	}
	touched_count = updates = 0;
	completed_pictures++;
	/* Cycle through 60, 120 and 240 Hz in play so even a slow machine
	   produces pictures with no update. main_time_advance_frame divides
	   the number of display intervals by this rate, so a higher rate
	   makes the same number of intervals count for less game time. */
	if (clock_place && (kind == KIND_CAMPAIGN || kind == KIND_MULTIPLAYER))
		*(short *)clock_place = (short)(60 << completed_pictures / PICTURES_PER_RATE % 3);
	if (completed_pictures % PICTURES_PER_SAMPLE == 0)
		write_counts();
}

__attribute__((visibility("hidden"))) void rate_enter(unsigned long function)
{
	unsigned long at = function - text_from;
	if (!numbers || at >= text_size)
		return;
	/* Entry into the next picture closes the previous one.
	   The first entry also identifies the thread whose calls we count. */
	if (function == pass)
	{
		if (in_loop)
			picture_done();
		else
			in_loop = 1;
	}
	if (!in_loop)
		return;
	if (function == tick)
		updates++;
	unsigned f = numbers[at];
	if (!f)
	{
		if (function_count + 1 >= FUNCTIONS)
			return;
		f = numbers[at] = ++function_count;
		places[f] = function;
	}
	/* Visit each function just once when this picture ends. */
	if (!now[f]++)
		touched[touched_count++] = f;
}

/* Reports each function entry to rate_enter and preserves the general-purpose registers
   and flags because the game can pass arguments in registers.
   The function address is the first argument, just above the 4-byte return address on entry.
   Saving eight registers and the flags adds 36 bytes, so the address is now at 40(%esp).
   The exit hook has nothing to count. */
__asm__(".text\n.globl __cyg_profile_func_enter\n.type __cyg_profile_func_enter, @function\n__cyg_profile_func_enter:\n"
	"pushal\npushfl\ncld\npushl 40(%esp)\ncall rate_enter\naddl $4, %esp\npopfl\npopal\nret\n"
	".globl __cyg_profile_func_exit\n.type __cyg_profile_func_exit, @function\n__cyg_profile_func_exit:\nret\n");
