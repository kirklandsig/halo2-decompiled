/* port/graphics/host/slow_test.c: the log's lines about slow frames
   (graphics_slow.c), a host C test of test.py's (one folder down, so
   port/link.py, which links every C file one level under port/, never takes
   it into the game). Which frames are slow, the words for each cause, the
   longest first, what a flood of slow frames writes and the line at the
   program's end, read back from the test's own error output. Each check
   prints "PASS slow <what>" or "FAIL slow <what>". */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../graphics.h"

#define MS 1000000ull

static int test_failures;

static void test_check(char const *what, int good)
{
	printf("%s slow %s\n", good ? "PASS" : "FAIL", what);
	if (!good)
		test_failures++;
}

/* what WORK writes on the error output of a process of its own, its
   exit-time functions run */
static char const *test_said(void (*work)(void))
{
	static char text[65536];
	size_t used = 0;
	ssize_t got;
	int ends[2], status;
	pid_t child;
	fflush(stdout);
	if (pipe(ends) != 0 || (child = fork()) < 0)
		return "";
	if (!child)
	{
		dup2(ends[1], 2);
		close(ends[0]);
		close(ends[1]);
		work();
		exit(0);
	}
	close(ends[1]);
	while (used + 1 < sizeof(text) && (got = read(ends[0], text + used, sizeof(text) - 1 - used)) > 0)
		used += (size_t)got;
	text[used] = 0;
	close(ends[0]);
	waitpid(child, &status, 0);
	return WIFEXITED(status) && !WEXITSTATUS(status) ? text : "";
}

static unsigned test_lines(char const *text, char const *with)
{
	unsigned n = 0;
	for (text = strstr(text, with); text; text = strstr(text + 1, with))
		n++;
	return n;
}

/* a frame of so many milliseconds, all of it the game's own work */
static void test_frame(unsigned ms, unsigned long second)
{
	struct port_slow_frame f;
	memset(&f, 0, sizeof(f));
	f.frame_ns = ms * MS;
	f.ns[PORT_TIME_GAME] = f.worked_ns = ms * MS;
	f.second = second;
	port_slow_frame(&f);
}

static void test_steady(void)
{
	int i;
	for (i = 0; i < 200; i++)
		test_frame(33, (unsigned long)i / 30);
}

static void test_one(void)
{
	struct port_slow_frame f;
	test_steady();
	/* counted in a frame that is not slow: not in the next one's line */
	port_slow_count(PORT_SLOW_SHADERS, 7);
	test_frame(34, 7);
	port_slow_count(PORT_SLOW_SHADERS, 2);
	port_slow_count(PORT_SLOW_TEXTURES, 5);
	port_slow_count(PORT_SLOW_TEXTURE_BYTES, 3140000);
	port_slow_waits_for("its room for triangles and textures was used up");
	port_slow_waited(9 * MS);
	port_slow_waits_for("a count of seen pixels");
	port_slow_waited(1 * MS);
	memset(&f, 0, sizeof(f));
	f.frame_ns = 200 * MS;
	f.ns[PORT_TIME_PIPELINE] = 120 * MS;
	f.ns[PORT_TIME_TEXTURE] = 20 * MS;
	f.ns[PORT_TIME_WAIT] = 10 * MS;
	f.ns[PORT_TIME_PACE] = 5 * MS;
	f.ns[PORT_TIME_GAME] = 45 * MS;
	f.worked_ns = 15 * MS;
	f.second = 65;
	f.draws = 412;
	f.triangles = 31200;
	f.on_card = 1;
	port_slow_frame(&f);
}

static void test_flood(void)
{
	int i;
	test_steady();
	/* a slow one among quick ones, 100 times in 50 seconds */
	for (i = 0; i < 1500; i++)
		test_frame(i % 15 ? 33 : 90, 10 + (unsigned long)i / 30);
}

static void test_always(void)
{
	int i;
	for (i = 0; i < 400; i++)
		test_frame(170, (unsigned long)i / 6);
}

static void test_sudden(void)
{
	int i;
	test_steady();
	for (i = 0; i < 400; i++)
		test_frame(170, 10 + (unsigned long)i / 6);
}

static void test_never(void)
{
	setenv("HALO2_PORT_SLOW_FRAMES", "0", 1);
	/* (graphics_time.c asks for no line then) */
	fprintf(stderr, "over %llu\n", (unsigned long long)port_slow_over());
}

static void test_other(void)
{
	setenv("HALO2_PORT_SLOW_FRAMES", "100", 1);
	test_steady();
	test_frame(95, 9);
	test_frame(105, 9);
}

int main(void)
{
	char const *said;
	unsetenv("HALO2_PORT_SLOW_FRAMES");
	{
		uint64_t usual = 0;
		int i, first = port_slow_judge(&usual, 900 * MS, 60 * MS), slow = 0;
		test_check("the first frame has none before it", !first);
		for (i = 0; i < 400; i++)
			slow += port_slow_judge(&usual, 33 * MS, 60 * MS);
		test_check("the frames after it are quick", !slow && usual > 32 * MS && usual < 34 * MS);
		test_check("61 ms are slow, 60 are not", port_slow_judge(&usual, 61 * MS, 60 * MS) &&
			!port_slow_judge(&usual, 60 * MS, 60 * MS));
		port_slow_judge(&usual, 20000 * MS, 60 * MS);
		test_check("a stop of 20 seconds does not hide what comes after it", usual < 40 * MS &&
			port_slow_judge(&usual, 90 * MS, 60 * MS));
	}
	said = test_said(test_one);
	test_check("the line: when, how long, each cause with its time, the longest first", strstr(said,
		"graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that "
		"nothing had drawn with before; 30 ms the game's thread stood still (it read the disk, or other programs had the "
		"processors); 20 ms 5 textures were made ready for the card (3.1 MB); 15 ms the game worked and drew (412 draws, 31200 "
		"triangles); 10 ms waited for the card (its room for triangles and textures was used up)\n") != NULL);
	test_check("the line at the end sums them up", strstr(said,
		"graphics: slow frames in this run: 1 of 202, the longest 200 ms, 200 ms together: 120 ms shaders, 30 ms the game's thread "
		"standing still, 20 ms textures, 15 ms the game's own work and its drawing, 10 ms waiting for the card\n") != NULL);
	said = test_said(test_flood);
	{
		unsigned const lines = test_lines(said, "a slow frame,");
		test_check("a hundred in 50 seconds: some 36 lines, the rest counted", lines >= 34 && lines <= 38 &&
			strstr(said, "more slow frames had no line)") != NULL);
		test_check("and all of them in the line at the end", strstr(said, "slow frames in this run: 100 of 1700") != NULL);
	}
	test_check("a computer that is slow all the time gets no line", !*test_said(test_always));
	{
		unsigned const lines = test_lines(test_said(test_sudden), "a slow frame,");
		test_check("one that becomes so gets them until it is known", lines >= 5 && lines <= 40);
	}
	test_check("0 turns them off", strstr(test_said(test_never), "over 0\n") != NULL);
	said = test_said(test_other);
	test_check("another limit", test_lines(said, "a slow frame,") == 1 && strstr(said, "105 ms, those before it") != NULL);
	{
		struct port_slow_frame f;
		char text[1200], small[40];
		memset(&f, 0, sizeof(f));
		f.frame_ns = 90 * MS;
		f.ns[PORT_TIME_PRESENT] = 50 * MS;
		f.ns[PORT_TIME_VERTEX] = f.ns[PORT_TIME_RASTER] = 20 * MS;
		f.worked_ns = 90 * MS;
		port_slow_text(text, sizeof(text), &f);
		test_check("the software path's: its threads, and the parts of a times' file in the work", strstr(text,
			"50 ms waited for the threads that draw the picture; 40 ms the game worked and drew") != NULL);
		memset(&f.ns, 0, sizeof(f.ns));
		f.ns[PORT_TIME_PIPELINE] = 60 * MS;
		f.counts[PORT_SLOW_SHADERS_IN_HAND] = 1;
		f.ns[PORT_TIME_TEXTURE] = 20 * MS;
		f.counts[PORT_SLOW_TEXTURES] = 0;
		f.counts[PORT_SLOW_TEXTURES_AGAIN] = 1;
		port_slow_text(text, sizeof(text), &f);
		test_check("a shader in a thread's hand; a texture filled once more", strstr(text,
			"60 ms waited for a shader the card's driver was still making; 20 ms 1 texture was made ready for the card (0.0 MB, 1 of "
			"them once more)") != NULL);
		f.counts[PORT_SLOW_LEVELS] = 1;
		f.counts[PORT_SLOW_SHADERS] = 1;
		port_slow_text(text, sizeof(text), &f);
		test_check("a level that came", strstr(text, "60 ms a level's shaders were made before its first picture, and the card's "
			"driver made 1 shader that nothing had drawn with before") != NULL);
		memset(small, 'x', sizeof(small));
		port_slow_text(small, sizeof(small) - 8, &f);
		test_check("a line too long for its room is cut", strlen(small) == sizeof(small) - 9 && small[sizeof(small) - 8] == 'x');
	}
	printf("slow frames' lines checked\ndone %d\n", test_failures);
	return test_failures != 0;
}
