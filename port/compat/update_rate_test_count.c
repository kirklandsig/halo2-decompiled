/* port/compat/update_rate_test_count.c: counts, for update_rate_test.py, how often each of the game's functions is called
   while one picture is made, kept apart by how many updates of the game that picture had.

   It is a library that is loaded into a program built with clang's -finstrument-functions (LD_PRELOAD): the program then
   calls __cyg_profile_func_enter at the start of every function. Only the thread that runs the main loop is counted.
   A function called once a picture has the same count in pictures with no update, one and two; one that belongs to the
   update has none, one and two times its count.

   HALO2_RATE_FILE   the file the counts go to; without it the library does nothing
   HALO2_RATE_PASS   the address of the main loop's one pass (a picture is counted from one call of it to the next)
   HALO2_RATE_TICK   the address of the game's update
   HALO2_RATE_TEXT   the first address of the program's code and the one behind its last
   HALO2_RATE_GAME   where the game keeps the pointer to its options, 0 for none; the kind of game is the word at +8
   HALO2_RATE_CLOCK  where the game keeps the display's rate (a short), 0 to leave it alone. The game measures a picture's
                     time in display intervals over this rate, so a larger one makes pictures shorter than an update. While
                     a game runs, it is set to 60, 120 and 240 in turn, 32 pictures each, so that every kind of
                     picture is seen on a slow machine too.

   Plain C99 for the 32-bit Linux host; it uses no SSE and no x87, because it is called from the middle of game code. */

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define FUNCTIONS 24000
#define KINDS 4   /* kinds of game: none, campaign, several players, the menus' */
#define UPDATES 4 /* updates in one picture: 0, 1, 2, 3 and more */

static unsigned long text_from, text_size, pass, tick, game, clock_place;
static unsigned short *numbers; /* a function's number by its address, 0 while it has none */
static unsigned long places[FUNCTIONS];
static unsigned count, now[FUNCTIONS], touched[FUNCTIONS], touched_count, updates;
static unsigned long pictures[KINDS][UPDATES], every;
static unsigned long calls[FUNCTIONS][KINDS][UPDATES], seen[FUNCTIONS][KINDS][UPDATES];
static void *loop_thread;
static char file[512], work[520];

static unsigned long number(char const *name, int part)
{
	char *text = getenv(name), *end;
	unsigned long value = text ? strtoul(text, &end, 0) : 0;
	return !text ? 0 : part ? strtoul(end, NULL, 0) : value;
}

__attribute__((constructor)) static void begin(void)
{
	char const *name = getenv("HALO2_RATE_FILE");
	if (!name || strlen(name) >= sizeof(file)) return;
	pass = number("HALO2_RATE_PASS", 0);
	tick = number("HALO2_RATE_TICK", 0);
	game = number("HALO2_RATE_GAME", 0);
	clock_place = number("HALO2_RATE_CLOCK", 0);
	text_from = number("HALO2_RATE_TEXT", 0);
	text_size = number("HALO2_RATE_TEXT", 1) - text_from;
	strcpy(file, name);
	strcat(strcpy(work, name), ".new");
	numbers = mmap(NULL, text_size * sizeof(*numbers), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (numbers == MAP_FAILED) numbers = NULL;
}

static void write_counts(void)
{
	FILE *out = fopen(work, "w");
	if (!out) return;
	for (int k = 0; k < KINDS; k++)
		for (int u = 0; u < UPDATES; u++)
			if (pictures[k][u]) fprintf(out, "pictures %d %d %lu\n", k, u, pictures[k][u]);
	for (unsigned i = 1; i <= count; i++)
		for (int k = 0; k < KINDS; k++)
			for (int u = 0; u < UPDATES; u++)
				if (calls[i][k][u]) fprintf(out, "%lx %d %d %lu %lu\n", places[i], k, u, calls[i][k][u], seen[i][k][u]);
	fclose(out);
	rename(work, file);
}

static void picture_done(void)
{
	unsigned kind = 0, u = updates < UPDATES ? updates : UPDATES - 1;
	unsigned long options = game ? *(unsigned long *)game : 0;
	if (options) kind = *(unsigned long *)(options + 8) % KINDS;
	if (loop_thread) pictures[kind][u]++;
	for (unsigned i = 0; i < touched_count; i++)
	{
		unsigned f = touched[i];
		calls[f][kind][u] += now[f];
		seen[f][kind][u]++;
		now[f] = 0;
	}
	touched_count = updates = 0;
	every++;
	if (clock_place && (kind == 1 || kind == 2)) *(short *)clock_place = (short)(60 << every / 32 % 3);
	if (every % 200 == 0) write_counts();
}

__attribute__((visibility("hidden"))) void rate_enter(unsigned long function)
{
	void *thread;
	unsigned long at = function - text_from;
	if (!numbers || at >= text_size) return;
	__asm__("movl %%gs:0, %0" : "=r"(thread));
	if (function == pass)
	{
		picture_done();
		loop_thread = thread;
	}
	if (thread != loop_thread) return;
	if (function == tick) updates++;
	unsigned f = numbers[at];
	if (!f)
	{
		if (count + 1 >= FUNCTIONS) return;
		f = numbers[at] = ++count;
		places[f] = function;
	}
	if (!now[f]++) touched[touched_count++] = f;
}

/* the entry keeps every register: a function of the game may be given arguments in any of them */
__asm__(".text\n.globl __cyg_profile_func_enter\n.type __cyg_profile_func_enter, @function\n__cyg_profile_func_enter:\n"
	"pushal\npushfl\ncld\npushl 40(%esp)\ncall rate_enter\naddl $4, %esp\npopfl\npopal\nret\n"
	".globl __cyg_profile_func_exit\n.type __cyg_profile_func_exit, @function\n__cyg_profile_func_exit:\nret\n");
