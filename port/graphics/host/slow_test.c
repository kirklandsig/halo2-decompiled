/* port/graphics/host/slow_test.c: tests of the log that graphics_slow.c
   writes for unusually slow frames and a frame rate that stays low.
   Check which frames get a line, how their causes are described and
   ordered, how often lines appear and what the final summary says. */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../graphics.h"

#define TEST_NAME "slow"
#include "host_test.h"

#define MS 1000000ull

/* Runs WORK in a child and returns its stderr, including the output of its exit handlers.
   The next call reuses the buffer. Returns an empty string if the child fails. */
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

/* Count occurrences of a marker that appears once per matching log line. */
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

/* At a checkpoint the game holds back two pictures. Of the game's
   35 ms of processor time, 21 ms go to loops waiting for reads. */
static struct port_slow_frame test_return(void)
{
	struct port_slow_frame f;
	memset(&f, 0, sizeof(f));
	f.frame_ns = 100 * MS;
	f.ns[PORT_TIME_GAME] = 38 * MS;
	f.ns[PORT_TIME_VERTEX] = 4 * MS;
	f.ns[PORT_TIME_PACE] = 58 * MS;
	f.worked_ns = 35 * MS;
	f.waits.ns[PORT_WORK_CHECKPOINT] = 17 * MS;
	f.waits.ns[PORT_WORK_LEVEL] = 5 * MS;
	f.waits.ns[PORT_WORK_NONE] = MS / 2;
	f.waits.own_ns = 21 * MS;
	f.held = 2;
	return f;
}

/* test_sleep lets wall time pass. test_work uses the thread's own processor time. */
static void test_sleep(unsigned ms)
{
	struct timespec rest = {0, (long)(ms * MS)};
	while (nanosleep(&rest, &rest) != 0)
	{
	}
}

static void test_work(unsigned ms)
{
	struct timespec own, end;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &end);
	end.tv_nsec += (long)(ms * MS);
	if (end.tv_nsec >= 1000000000)
	{
		end.tv_nsec -= 1000000000;
		end.tv_sec++;
	}
	do
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &own);
	while (own.tv_sec < end.tv_sec || (own.tv_sec == end.tv_sec && own.tv_nsec < end.tv_nsec));
}

static void test_measured(void)
{
	port_time_enter(PORT_TIME_VERTEX);
	port_time_leave();
	port_time_frame();

	/* Measure one frame with graphics_time.c. Two blank waits mean one
	   picture held back. The 40 ms of work include 15 ms on vertices. */
	port_time_blank_wait();
	port_time_enter(PORT_TIME_PACE);
	test_sleep(70);
	port_time_leave();
	test_work(25);
	port_time_enter(PORT_TIME_VERTEX);
	test_work(15);
	port_time_leave();
	test_sleep(50);
	port_time_blank_wait();
	port_time_frame();
}

/* the same with every part timed, as in the app and with a times' file */
static void test_measured_whole(void)
{
	setenv("HALO2_PORT_GRAPHICS_TIMES", "/dev/null", 1);
	test_measured();
}

static unsigned long test_ms_before(char const *said, char const *words)
{
	char const *at = strstr(said, words);
	while (at && at > said && at[-1] >= '0' && at[-1] <= '9')
		at--;
	return at ? strtoul(at, NULL, 10) : 0;
}

static void test_check_measured(char const *what, char const *said)
{
	unsigned long const worked = test_ms_before(said, " ms the game worked"),
		held = test_ms_before(said, " ms the game held 1 picture back"),
		still = test_ms_before(said, " ms the game's thread stood still");
	/* On a busy machine either sleep may take longer. */
	test_check(what, worked >= 39 && worked <= 50 && held >= 69 && still >= 49);
}

static void test_flood(void)
{
	int i;
	test_steady();
	/* 100 slow frames in 50 seconds. The log allows 24 lines at once
	   and one more every four seconds, about 36 lines in all. */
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

/* A frame of ms milliseconds with 21 waits to read pictures back from
   the card and one wait for earlier frames to finish. */
static void test_waiting(unsigned ms, unsigned long second)
{
	struct port_slow_frame f;
	int i;
	memset(&f, 0, sizeof(f));
	for (i = 0; i < 21; i++)
	{
		port_slow_waits_for("a picture the game reads");
		port_slow_waited(MS / 2);
		port_slow_count(PORT_SLOW_BROUGHT_BACK, 1);
		port_slow_count(PORT_SLOW_COMPARES, 8);
		port_slow_count(PORT_SLOW_COMPARE_BYTES, 512 * 1024);
		port_time_count(PORT_COUNT_COPIES);
	}
	port_slow_waits_for("it was still drawing the pictures before");
	port_slow_waited(MS / 2);
	port_time_pass(1);
	port_time_pass(2);
	f.frame_ns = ms * MS;
	f.ns[PORT_TIME_VERTEX] = 7 * MS;
	f.ns[PORT_TIME_PUSH] = f.ns[PORT_TIME_DRAW] = f.ns[PORT_TIME_CLEAR] = 1 * MS;
	f.ns[PORT_TIME_COMPARE] = 2 * MS + MS / 4;
	f.ns[PORT_TIME_WAIT] = 11 * MS;
	f.ns[PORT_TIME_GAME] = f.frame_ns - 23 * MS - MS / 4;
	f.second = second;
	f.draws = 412;
	f.triangles = 31200;
	port_slow_frame(&f);
}

/* a minute and a half at 45 ms */
static void test_low(void)
{
	int i;
	for (i = 0; i < 2000; i++)
		test_waiting(45, 60 + (unsigned long)i * 45 / 1000);
}

/* what is no steady fall: a second and a half of loading, some late pictures, and the pace of a 50 Hz display */
static void test_not_low(void)
{
	int i;
	for (i = 0; i < 900; i++)
		test_waiting(i == 200 ? 1500 : i % 15 ? 33 : 50, (unsigned long)i / 30);
	port_graphics.parameters.FullScreen_RefreshRateInHz = 50;
	for (i = 0; i < 900; i++)
		test_waiting(40, 30 + (unsigned long)i / 25);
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
	{
		struct port_slow_frame f = test_return();
		struct port_slow_rest rest = port_slow_rest(&f);
		char text[1200];
		port_slow_text(text, sizeof(text), &f);
		test_check("a wait that kept the processor busy is no work, and what is left stood still", rest.waited == 22 * MS + MS / 2 &&
			rest.worked == 14 * MS && rest.still == 5 * MS + MS / 2);
		test_check("the line of a return: the pictures held back, what the game waited for, its work", strstr(text,
			". 58 ms the game held 2 pictures back, as the console does at a return to a checkpoint, a cut or a new place, until the "
			"textures there are read; 23 ms the game waited for its checkpoint (17 ms), a level's data (5 ms); 14 ms the game worked "
			"and drew (0 draws, 0 triangles); 6 ms the game's thread stood still") != NULL);
		memset(&f.waits, 0, sizeof(f.waits));
		f.waits.ns[PORT_WORK_COPY] = 30 * MS;
		f.waits.own_ns = 2 * MS;
		f.held = 0;
		f.ns[PORT_TIME_VERTEX] = 0;
		f.ns[PORT_TIME_PACE] = 50 * MS;
		port_slow_text(text, sizeof(text), &f);
		test_check("one wait has no time of its own, and the pace of one picture is no cause", strstr(text,
			". 30 ms the game waited for a map's copy on its way to the disk; 8 ms the game worked and drew (0 draws, 0 triangles)") != NULL &&
			!strstr(text, "display"));
		f.ns[PORT_TIME_PACE] = 51 * MS;
		port_slow_text(text, sizeof(text), &f);
		test_check("a frame that did little but wait for the display says so",
			strstr(text, ". 51 ms waited for the display; 30 ms") != NULL);
		f.waits.ns[PORT_WORK_COPY] = 300 * MS;
		f.waits.own_ns = 300 * MS;
		rest = port_slow_rest(&f);
		test_check("no wait is longer than its frame", rest.waited == 38 * MS && !rest.worked && !rest.still);
	}
	test_check_measured("the thread's own time, beside the clock", test_said(test_measured));
	test_check_measured("and with every part timed", test_said(test_measured_whole));
	said = test_said(test_flood);
	{
		unsigned const lines = test_lines(said, "a slow frame,");
		test_check("a hundred in 50 seconds: some 36 lines, the rest counted", lines >= 34 && lines <= 38 &&
			strstr(said, "more slow frames had no line)") != NULL);
		test_check("and all of them in the line at the end", strstr(said, "slow frames in this run: 100 of 1700") != NULL);
	}
	said = test_said(test_always);
	test_check("a computer that is slow all the time gets no such line, but one of its rate", !test_lines(said, "a slow frame,") &&
		test_lines(said, "graphics: ") == 1 && strstr(said, "graphics: 5.8 pictures a second,") != NULL);
	said = test_said(test_low);
	test_check("a rate that stays low: a picture's time by its parts, why it waits and how often, and what it does", strstr(said,
		"graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 "
		"vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; it was still "
		"drawing the pictures before: 0.5, 1.0 times). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought "
		"back from the card 21, textures compared 168 (10752 KB)\n") != NULL);
	test_check("and again every 900 pictures while it does", test_lines(said, "graphics: ") == 3);
	test_check("none for a stop, for late pictures or at 50 Hz", !test_lines(test_said(test_not_low), "pictures a second"));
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
		/* the vertices and the drawing beside the game: 100 ms, of which the game worked 20 and waited 80 */
		memset(&f, 0, sizeof(f));
		f.frame_ns = 100 * MS;
		f.ns[PORT_TIME_GAME] = f.worked_ns = 20 * MS;
		f.ns[PORT_TIME_SECOND] = 80 * MS;
		f.ns[PORT_TIME_VERTEX] = f.beside_ns[PORT_TIME_VERTEX] = 30 * MS;
		f.ns[PORT_TIME_DRAW] = f.beside_ns[PORT_TIME_DRAW] = 35 * MS;
		f.ns[PORT_TIME_PIPELINE] = f.beside_ns[PORT_TIME_PIPELINE] = 25 * MS;
		f.draws = 412;
		f.triangles = 31200;
		port_slow_text(text, sizeof(text), &f);
		test_check("a second thread: what the game waited for it, its shaders by their own words", strstr(text,
			". 55 ms the game waited for the second thread, which drew (412 draws, 31200 triangles); 25 ms shaders were put "
			"together; 20 ms the game worked and drew (412 draws, 31200 triangles)") != NULL);
		f.ns[PORT_TIME_PIPELINE] = f.beside_ns[PORT_TIME_PIPELINE] = 200 * MS;
		port_slow_text(text, sizeof(text), &f);
		test_check("no longer than the game waited", strstr(text, ". 80 ms shaders were put together; 20 ms the game worked") != NULL);
		memset(small, 'x', sizeof(small));
		port_slow_text(small, sizeof(small) - 8, &f);
		test_check("a line too long for its room is cut", strlen(small) == sizeof(small) - 9 && small[sizeof(small) - 8] == 'x');
	}
	printf("slow frames' lines checked\n");
	return test_done();
}
