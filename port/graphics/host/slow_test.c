/* Test the slow frame log in graphics_slow.c and the frame measurements
   in graphics_time.c. Start with main for the checks.
   test_said runs a case in a child process and collects its log through exit.

   The log tests check unusually slow frames and a frame rate that stays low.
   They check which frames get a line, how the log describes and orders
   the causes, how often lines appear and what the final summary says.
   The timing tests check the counts for each frame, which part accounts
   for a nested wait and how the clocks distinguish work from sleep. */

#define _GNU_SOURCE
#include <pthread.h>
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
#define TEST_LINE_ROOM 1200

/* Runs WORK in a child and returns its stderr, including the output of its exit handlers.
   The next call reuses the buffer. A failed child must not look like a quiet log. */
static char const *test_said(void (*work)(void))
{
	static char text[65536];
	size_t used = 0;
	ssize_t got;
	int ends[2], status;
	pid_t child;
	fflush(stdout);
	if (pipe(ends) != 0 || (child = fork()) < 0)
	{
		test_check("start the log process", 0);
		return "";
	}
	if (!child)
	{
		if (dup2(ends[1], 2) < 0)
			_exit(1);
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
	if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) || got != 0)
		test_check("read the whole log from a successful child", 0);
	return text;
}

/* Count occurrences of a marker that appears once per matching log line. */
static unsigned test_lines(char const *text, char const *with)
{
	unsigned n = 0;
	for (text = strstr(text, with); text; text = strstr(text + 1, with))
		n++;
	return n;
}

/* Gives the log a frame of so many milliseconds of the game's own work.
   second is the time into the run in seconds. */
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

/* Closing the window can run the exit handlers on another thread.
   One frame can finish on either side of the summary. The last one
   finishes while an earlier exit handler is still running. */
static pthread_t game;

/* The game's thread and the one that closes wait here for each other. */
static void test_meet(void)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static pthread_cond_t met = PTHREAD_COND_INITIALIZER;
	static unsigned came;
	pthread_mutex_lock(&lock);
	const unsigned meeting = came++ / 2;
	pthread_cond_broadcast(&met);
	while (came / 2 == meeting)
		pthread_cond_wait(&met, &lock);
	pthread_mutex_unlock(&lock);
}

static void *test_draw_until_exit(void *unused)
{
	(void)unused;
	test_frame(33, 0);
	test_frame(90, 1);
	test_meet();
	test_frame(4300, 5); /* both the longest frame and the total cross 32 bits in nanoseconds */
	test_meet();
	test_frame(150, 6);
	return NULL;
}

static void test_after_summary(void)
{
	test_meet();
	pthread_join(game, NULL);
}

static void test_close_while_drawing(void)
{
	if (atexit(test_after_summary) || pthread_create(&game, NULL, test_draw_until_exit, NULL))
		_exit(1);
	test_meet();
}

/* Log a single slow frame after a steady run and a quick frame that made shaders. */
static void test_log_one_slow_frame(void)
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

/* Log a frame with five reasons for waits, one more than PORT_SLOW_WHYS keeps.
   The last slot collects the fourth and fifth and reaches the reporting threshold only with both. */
static void test_wait_overflow(void)
{
	struct port_slow_frame f = { 0 };
	int i;
	test_steady();
	port_slow_waited(2 * MS);
	for (i = 0; i < 2; i++)
	{
		port_slow_waits_for("first");
		port_slow_waited(MS);
	}
	port_slow_waits_for("second");
	port_slow_waited(2 * MS);
	port_slow_waits_for("third");
	port_slow_waited(MS);
	port_slow_waits_for("overflow");
	port_slow_waited(MS);
	f.frame_ns = 100 * MS;
	f.ns[PORT_TIME_WAIT] = f.ns[PORT_TIME_PIPELINE] = 8 * MS;
	port_slow_frame(&f);
}

/* Make a checkpoint frame in which the game holds back two pictures. Of the game's
   35 ms of processor time, 21 ms go to waiting loops. */
static struct port_slow_frame test_checkpoint_frame(void)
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

	/* The short frame above gives the usual time, as a first frame is never slow.
	   Measure one more frame with graphics_time.c. Two blank waits mean one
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

/* Write three rows of the times file to stderr. The first two frames each have draws, triangles
   and backend commands of their own. The third has none, so its counts must be zero. */
static void test_frame_counts(void)
{
	setenv("HALO2_PORT_GRAPHICS_TIMES", "/dev/stderr", 1);
	port_target_counts.backend_draws = 3;
	port_target_counts.software_draws = 2;
	port_target_counts.triangles = 17;
	port_time_pass(1);
	port_time_count(PORT_COUNT_COPIES);
	port_time_frame();
	port_target_counts.software_draws++;
	port_target_counts.triangles += 4;
	port_time_pass(1);
	port_time_pass(2);
	port_time_count(PORT_COUNT_BARRIERS);
	port_time_frame();
	port_time_frame();
}

/* The text of a row's count columns, with a tab before, between and after them.
   Keep the exact tab separators in graphics_time.c's column order. */
#define COUNT_COLUMNS(waits, draws, triangles, passes, switches, barriers, copies) \
	"\t" #waits "\t" #draws "\t" #triangles "\t" #passes "\t" #switches "\t" #barriers "\t" #copies "\t"

/* Returns true if a row of the times file has these count columns.
   row is the start of the row: a newline, the frame number and a tab.
   The count columns follow the frame number, duration and times for each part. */
static int test_row_counts(char const *text, char const *row, char const *counts)
{
	char const *at = strstr(text, row);
	int column;
	for (column = 0; at && column < 2 + PORT_TIME_PARTS; column++)
		at = strchr(at + 1, '\t');
	return at && !strncmp(at, counts, strlen(counts));
}

/* Simulate a draw that finishes during the next tick. The wait for the
   second thread and the draw belong to the first row. The blank and its
   pace time belong to the next tick, even though they came first. */
static void test_two_ticks(void)
{
	setenv("HALO2_PORT_GRAPHICS_TIMES", "/dev/stderr", 1);
	port_time_queue_swap();
	port_time_paced();
	test_sleep(10);
	port_time_blank_wait();
	port_time_enter(PORT_TIME_PACE);
	test_sleep(12);
	port_time_leave();
	port_target_counts.backend_draws++;
	port_time_enter(PORT_TIME_SECOND);
	test_sleep(15);
	port_time_leave();
	port_time_frame();
	port_target_counts.software_draws += 2;
	port_time_frame();
}

static long test_part_us(char const *text, char const *row, int part)
{
	char const *at = strstr(text, row);
	for (int i = 0; at && i < 2 + part; i++)
		at = strchr(at + 1, '\t');
	return at ? strtol(at + 1, NULL, 10) : -1;
}

static void test_queued_times(void)
{
	char const *text = test_said(test_two_ticks);
	test_check("the first picture owns its draw and only its final wait",
		test_row_counts(text, "\n1\t", COUNT_COLUMNS(0, 1, 0, 0, 0, 0, 0)) &&
		test_part_us(text, "\n1\t", PORT_TIME_SECOND) >= 15000 &&
		test_part_us(text, "\n1\t", PORT_TIME_PACE) == 0);
	test_check("the next tick keeps its own pace and draws",
		test_row_counts(text, "\n2\t", COUNT_COLUMNS(0, 2, 0, 0, 0, 0, 0)) &&
		test_part_us(text, "\n2\t", PORT_TIME_GAME) >= 10000 &&
		test_part_us(text, "\n2\t", PORT_TIME_SECOND) == 0 &&
		test_part_us(text, "\n2\t", PORT_TIME_PACE) >= 12000);
}

/* Nest untimed parts beyond the timing stack, then print how many waits the texture part and the game own.
   Each must own one. */
static void test_nested_waits(void)
{
	enum { TEST_NESTING_DEPTH = 32 };   /* Exceed the 16 entries of PORT_TIME_DEPTH in graphics_time.c. */
	struct port_time_totals times;
	int i;
	port_time_enter(PORT_TIME_TEXTURE);
	for (i = 0; i < TEST_NESTING_DEPTH; i++)
		port_time_enter(PORT_TIME_VERTEX);
	for (i = 0; i < TEST_NESTING_DEPTH; i++)
		port_time_leave();
	port_time_enter(PORT_TIME_WAIT);
	port_time_leave();
	port_time_leave();
	port_time_enter(PORT_TIME_WAIT);
	port_time_leave();
	port_time_totals_get(&times);
	fprintf(stderr, "waits %lu %lu\n", times.waits[PORT_TIME_TEXTURE], times.waits[PORT_TIME_GAME]);
}

/* Repeats the frame measurement with every part timed, as in the app.
   Requesting a timing file enables full timing. */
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

/* Returns true if the log reports 39 to 50 ms of work, at least 69 ms holding
   a picture back and at least 49 ms with the thread idle.
   Either sleep can run long on a busy machine. */
static int test_measured_times_match(char const *said)
{
	unsigned long const worked = test_ms_before(said, " ms the game worked"),
		held = test_ms_before(said, " ms the game held 1 picture back"),
		still = test_ms_before(said, " ms the game's thread stood still");
	return worked >= 39 && worked <= 50 && held >= 69 && still >= 49;
}

/* Send 100 slow frames in 50 seconds after a steady run.
   The log allows 24 lines at once and one more every four seconds, about 36 lines in all. */
static void test_log_burst(void)
{
	int i;
	test_steady();
	for (i = 0; i < 1500; i++)
		test_frame(i % 15 ? 33 : 90, 10 + (unsigned long)i / 30);
}

/* Send 400 frames of 170 ms, counting six pictures per second from the given start. */
static void test_slow_run(unsigned long start)
{
	int i;
	for (i = 0; i < 400; i++)
		test_frame(170, start + (unsigned long)i / 6);
}

static void test_slow_from_start(void)
{
	test_slow_run(0);
}

static void test_slow_after_steady_run(void)
{
	test_steady();
	test_slow_run(10);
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

/* Keep the frame time at 45 ms for a minute and a half. */
static void test_log_low_rate(void)
{
	int i;
	for (i = 0; i < 2000; i++)
		test_waiting(45, 60 + (unsigned long)i * 45 / 1000);
}

/* Send frames that must get no rate report: a second and a half of loading, some late pictures,
   and the pace of a 50 Hz display. */
static void test_not_low(void)
{
	int i;
	for (i = 0; i < 900; i++)
		test_waiting(i == 200 ? 1500 : i % 15 ? 33 : 50, (unsigned long)i / 30);
	port_graphics.parameters.FullScreen_RefreshRateInHz = 50;
	for (i = 0; i < 900; i++)
		test_waiting(40, 30 + (unsigned long)i / 25);
}

static void test_disabled_limit(void)
{
	struct port_time_totals times;
	unsetenv("HALO2_PORT_GRAPHICS_TIMES");
	unsetenv("HALO2_PORT_FRAME_FILE");
	setenv("HALO2_PORT_SLOW_FRAMES", "0", 1);
	/* The first entry must see that timing is off before it counts any thread. */
	port_time_enter(PORT_TIME_WAIT);
	port_time_leave();
	port_time_frame();
	port_time_totals_get(&times);
	fprintf(stderr, "frames %lu waits %lu other threads %lu\n", times.frames, times.waits[PORT_TIME_GAME], times.other_threads);
	fprintf(stderr, "over %llu\n", (unsigned long long)port_slow_over());
}

static void test_100_ms_limit(void)
{
	setenv("HALO2_PORT_SLOW_FRAMES", "100", 1);
	test_steady();
	test_frame(95, 9);
	test_frame(105, 9);
}

/* Check that a long first frame has no earlier frame to exceed. */
static void test_first_frame_has_no_comparison(uint64_t *usual)
{
	int first = port_slow_judge(usual, 900 * MS, 60 * MS);
	test_check("the first frame has none before it", !first);
}

/* Check how the usual time settles after the long first frame. */
static void test_quick_frames_settle_near_33_ms(uint64_t *usual)
{
	int i, slow = 0;
	for (i = 0; i < 400; i++)
		slow += port_slow_judge(usual, 33 * MS, 60 * MS);
	test_check("the frames after it are quick", !slow && *usual > 32 * MS && *usual < 34 * MS);
}

/* Check the limit itself and the next millisecond. */
static void test_only_frames_above_the_limit_are_slow(uint64_t *usual)
{
	test_check("61 ms are slow, 60 are not", port_slow_judge(usual, 61 * MS, 60 * MS) &&
		!port_slow_judge(usual, 60 * MS, 60 * MS));
}

/* Check that a twenty-second pause leaves a 90 ms frame visible. */
static void test_long_stop_does_not_hide_the_next_delay(uint64_t *usual)
{
	port_slow_judge(usual, 20000 * MS, 60 * MS);
	test_check("a stop of 20 seconds does not hide what comes after it", *usual < 40 * MS &&
		port_slow_judge(usual, 90 * MS, 60 * MS));
}

/* Check the time into the run, the frame length and the order of the causes. */
static void test_line_lists_longest_causes_first(char const *said)
{
	test_check("the line: when, how long, each cause with its time, the longest first", strstr(said,
		"graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that "
		"nothing had drawn with before; 30 ms the game's thread stood still (it read the disk, or other programs had the "
		"processors); 20 ms 5 textures were made ready for the card (3.1 MB); 15 ms the game worked and drew (412 draws, 31200 "
		"triangles); 10 ms waited for the card (its room for triangles and textures was used up)\n") != NULL);
}

/* Check the frame counts and time per cause at exit. */
static void test_summary_totals_the_causes(char const *said)
{
	test_check("the line at the end sums them up", strstr(said,
		"graphics: slow frames in this run: 1 of 202, the longest 200 ms, 200 ms together: 120 ms shaders, 30 ms the game's thread "
		"standing still, 20 ms textures, 15 ms the game's own work and its drawing, 10 ms waiting for the card\n") != NULL);
}

/* Check the split between waiting, working and standing still. */
static void test_busy_waits_count_as_waits(struct port_slow_rest rest)
{
	test_check("a wait that kept the processor busy is no work, and what is left stood still", rest.waited == 22 * MS + MS / 2 &&
		rest.worked == 14 * MS && rest.still == 5 * MS + MS / 2);
}

/* Check the held pictures, individual waits and remaining work at a checkpoint. */
static void test_checkpoint_line_explains_the_delay(char const *text)
{
	test_check("the line of a return: the pictures held back, what the game waited for, its work", strstr(text,
		". 58 ms the game held 2 pictures back, as the console does at a return to a checkpoint, a cut or a new place, until the "
		"textures there are read; 23 ms the game waited for its checkpoint (17 ms), a level's data (5 ms); 14 ms the game worked "
		"and drew (0 draws, 0 triangles); 6 ms the game's thread stood still") != NULL);
}

/* Check that a lone wait needs no breakdown and a display wait of half the frame goes unmentioned. */
static void test_one_wait_omits_the_breakdown_and_pace(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	memset(&f->waits, 0, sizeof(f->waits));
	f->waits.ns[PORT_WORK_COPY] = 30 * MS;
	f->waits.own_ns = 2 * MS;
	f->held = 0;
	f->ns[PORT_TIME_VERTEX] = 0;
	f->ns[PORT_TIME_PACE] = 50 * MS;
	port_slow_text(text, sizeof(text), f);
	test_check("one wait has no time of its own, and the pace of one picture is no cause", strstr(text,
		". 30 ms the game waited for a map's copy on its way to the disk; 8 ms the game worked and drew (0 draws, 0 triangles)") != NULL &&
		!strstr(text, "display"));
}

/* Check that a display wait over half the 100 ms frame is a cause. The 50 ms before were exactly half. */
static void test_display_wait_over_50_ms_is_named(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	f->ns[PORT_TIME_PACE] = 51 * MS;
	port_slow_text(text, sizeof(text), f);
	test_check("a frame that did little but wait for the display says so",
		strstr(text, ". 51 ms waited for the display; 30 ms") != NULL);
}

/* Check that an oversized wait consumes at most the available time. */
static void test_wait_fits_in_the_frame(struct port_slow_frame *f)
{
	struct port_slow_rest rest;
	f->waits.ns[PORT_WORK_COPY] = 300 * MS;
	f->waits.own_ns = 300 * MS;
	rest = port_slow_rest(f);
	test_check("no wait is longer than its frame", rest.waited == 38 * MS && !rest.worked && !rest.still);
}

/* Follow the same frame from a checkpoint return through changes to its waits. */
static void test_waits_at_a_checkpoint(void)
{
	struct port_slow_frame f = test_checkpoint_frame();
	struct port_slow_rest rest = port_slow_rest(&f);
	char text[TEST_LINE_ROOM];
	port_slow_text(text, sizeof(text), &f);
	test_busy_waits_count_as_waits(rest);
	test_checkpoint_line_explains_the_delay(text);
	test_one_wait_omits_the_breakdown_and_pace(&f);
	test_display_wait_over_50_ms_is_named(&f);
	test_wait_fits_in_the_frame(&f);
}

/* Check the processor and wall clocks with only the rare parts timed. */
static void test_rare_parts_separate_work_from_sleep(void)
{
	test_check("the thread's own time, beside the clock", test_measured_times_match(test_said(test_measured)));
}

/* Check the same clocks with every part timed. */
static void test_all_parts_separate_work_from_sleep(void)
{
	test_check("and with every part timed", test_measured_times_match(test_said(test_measured_whole)));
}

/* Check how many of a hundred slow frames get a line in fifty seconds. */
static void test_burst_limits_lines_and_counts_omissions(char const *said)
{
	unsigned const lines = test_lines(said, "a slow frame,");
	test_check("a hundred in 50 seconds: some 36 lines, the rest counted", lines >= 34 && lines <= 38 &&
		strstr(said, "more slow frames had no line)") != NULL);
}

/* Check that the final count includes frames whose lines were suppressed. */
static void test_summary_counts_the_whole_burst(char const *said)
{
	test_check("and all of them in the line at the end", strstr(said, "slow frames in this run: 100 of 1700") != NULL);
}

/* Check that a steady low rate produces just the rate report. */
static void test_steady_delays_only_report_the_rate(void)
{
	char const *said = test_said(test_slow_from_start);
	test_check("a computer that is slow all the time gets no such line, but one of its rate", !test_lines(said, "a slow frame,") &&
		test_lines(said, "graphics: ") == 1 && strstr(said, "graphics: 5.8 pictures a second,") != NULL);
}

/* Check the average times, reasons for waits and work per picture. */
static void test_low_rate_report_accounts_for_each_picture(char const *said)
{
	test_check("a rate that stays low: a picture's time by its parts, why it waits and how often, and what it does", strstr(said,
		"graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 "
		"vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; it was still "
		"drawing the pictures before: 0.5, 1.0 times). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought "
		"back from the card 21, textures compared 168 (10752 KB)\n") != NULL);
}

/* Count the reports over 2,000 pictures. The 900-picture wait sets the earliest
   start of another measurement, so the count alone says nothing about spacing. */
static void test_three_rate_reports_in_2000_pictures(char const *said)
{
	test_check("2,000 pictures produce three rate reports", test_lines(said, "graphics: ") == 3);
}

/* Check that the rate report distinguishes a sustained slowdown from other delays. */
static void test_brief_delays_and_50_hz_skip_the_rate_report(void)
{
	test_check("none for a stop, for late pictures or at 50 Hz", !test_lines(test_said(test_not_low), "pictures a second"));
}

/* Check how many individual slow frame lines appear after a sudden drop in speed. */
static void test_count_lines_after_slowdown(void)
{
	unsigned const lines = test_lines(test_said(test_slow_after_steady_run), "a slow frame,");
	test_check("one that becomes so gets them until it is known", lines >= 5 && lines <= 40);
}

/* Check that a zero setting disables the slow frame limit. */
static void test_zero_disables_slow_frames(void)
{
	char const *said = test_said(test_disabled_limit);
	test_check("0 turns them off", strstr(said, "over 0\n") != NULL);
	test_check("disabled timing ignores the first entry and frame",
		strstr(said, "frames 0 waits 0 other threads 0\n") != NULL);
}

/* Check that a 100 ms limit separates the 95 ms and 105 ms frames. */
static void test_custom_limit_selects_only_the_longer_frame(void)
{
	char const *said = test_said(test_100_ms_limit);
	test_check("another limit", test_lines(said, "a slow frame,") == 1 && strstr(said, "105 ms, those before it") != NULL);
}

/* Check how the software path accounts for vertices, rasterizing and waiting for drawing threads. */
static void test_software_drawing_separates_work_from_thread_waits(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	memset(f, 0, sizeof(*f));
	f->frame_ns = 90 * MS;
	f->ns[PORT_TIME_PRESENT] = 50 * MS;
	f->ns[PORT_TIME_VERTEX] = f->ns[PORT_TIME_RASTER] = 20 * MS;
	f->worked_ns = 90 * MS;
	port_slow_text(text, sizeof(text), f);
	test_check("the software path's: its threads, and the parts of a times' file in the work", strstr(text,
		"50 ms waited for the threads that draw the picture; 40 ms the game worked and drew") != NULL);
}

/* Check the words for a shader already being made and a texture filled again. */
static void test_line_names_pending_shader_and_repeated_texture(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	memset(&f->ns, 0, sizeof(f->ns));
	f->ns[PORT_TIME_PIPELINE] = 60 * MS;
	f->counts[PORT_SLOW_SHADERS_IN_HAND] = 1;
	f->ns[PORT_TIME_TEXTURE] = 20 * MS;
	f->counts[PORT_SLOW_TEXTURES] = 0;
	f->counts[PORT_SLOW_TEXTURES_AGAIN] = 1;
	port_slow_text(text, sizeof(text), f);
	test_check("a shader in a thread's hand; a texture filled once more", strstr(text,
		"60 ms waited for a shader the card's driver was still making; 20 ms 1 texture was made ready for the card (0.0 MB, 1 of "
		"them once more)") != NULL);
}

/* Check how the line describes shaders prepared before the first picture of a level. */
static void test_line_distinguishes_level_shaders_from_new_shaders(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	f->counts[PORT_SLOW_LEVELS] = 1;
	f->counts[PORT_SLOW_SHADERS] = 1;
	port_slow_text(text, sizeof(text), f);
	test_check("a level that came", strstr(text, "60 ms a level's shaders were made before its first picture, and the card's "
		"driver made 1 shader that nothing had drawn with before") != NULL);
}

/* Check how shader time reduces the wait attributed to the second thread's drawing. */
static void test_second_thread_reports_shader_time_separately(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	/* In a 100 ms frame the game worked 20 ms and waited 80 ms. The second thread spent 90 ms. */
	memset(f, 0, sizeof(*f));
	f->frame_ns = 100 * MS;
	f->ns[PORT_TIME_GAME] = f->worked_ns = 20 * MS;
	f->ns[PORT_TIME_SECOND] = 80 * MS;
	f->ns[PORT_TIME_VERTEX] = f->beside_ns[PORT_TIME_VERTEX] = 30 * MS;
	f->ns[PORT_TIME_DRAW] = f->beside_ns[PORT_TIME_DRAW] = 35 * MS;
	f->ns[PORT_TIME_PIPELINE] = f->beside_ns[PORT_TIME_PIPELINE] = 25 * MS;
	f->draws = 412;
	f->triangles = 31200;
	port_slow_text(text, sizeof(text), f);
	test_check("a second thread: what the game waited for it, its shaders by their own words", strstr(text,
		". 55 ms the game waited for the second thread, which drew (412 draws, 31200 triangles); 25 ms shaders were put "
		"together; 20 ms the game worked and drew (412 draws, 31200 triangles)") != NULL);
}

/* Check that shaders take at most the time the game waited for the second thread. */
static void test_shader_time_fits_in_the_second_thread_wait(struct port_slow_frame *f)
{
	char text[TEST_LINE_ROOM];
	f->ns[PORT_TIME_PIPELINE] = f->beside_ns[PORT_TIME_PIPELINE] = 200 * MS;
	port_slow_text(text, sizeof(text), f);
	test_check("no longer than the game waited", strstr(text, ". 80 ms shaders were put together; 20 ms the game worked") != NULL);
}

/* Check the shortened line and the first byte beyond the space offered. */
static void test_short_buffer_truncates_the_line(struct port_slow_frame const *f)
{
	char small[40];
	memset(small, 'x', sizeof(small));
	port_slow_text(small, sizeof(small) - 8, f);
	test_check("a line too long for its room is cut", strlen(small) == sizeof(small) - 9 && small[sizeof(small) - 8] == 'x');
}

/* Check the log as the drawing work changes on the same frame record. */
static void test_drawing_times(void)
{
	struct port_slow_frame f;
	test_software_drawing_separates_work_from_thread_waits(&f);
	test_line_names_pending_shader_and_repeated_texture(&f);
	test_line_distinguishes_level_shaders_from_new_shaders(&f);
	test_second_thread_reports_shader_time_separately(&f);
	test_shader_time_fits_in_the_second_thread_wait(&f);
	test_short_buffer_truncates_the_line(&f);
}

/* Check the timing rules and log lines, sharing each child's output until the next capture. */
int main(void)
{
	char const *said;
	uint64_t usual;
	unsetenv("HALO2_PORT_SLOW_FRAMES");
	usual = 0;
	test_first_frame_has_no_comparison(&usual);
	test_quick_frames_settle_near_33_ms(&usual);
	test_only_frames_above_the_limit_are_slow(&usual);
	test_long_stop_does_not_hide_the_next_delay(&usual);

	said = test_said(test_log_one_slow_frame);
	test_line_lists_longest_causes_first(said);
	test_summary_totals_the_causes(said);
	said = test_said(test_close_while_drawing);
	test_check("the exit report counts only whole frames and ends the slow frame log",
		test_lines(said, "slow frames in this run:") == 1 && !strstr(said, "150 ms") &&
		(strstr(said, "1 of 2, the longest 90 ms, 90 ms together: 90 ms the game's own work and its drawing\n") ||
		 strstr(said, "2 of 3, the longest 4300 ms, 4390 ms together: 4390 ms the game's own work and its drawing\n")));
	said = test_said(test_wait_overflow);
	test_check("equal causes keep their order and the last wait reason collects overflow", strstr(said,
		"8 ms shaders were put together; 8 ms waited for the card (its commands; first; second; third)") != NULL &&
		strstr(said, "8 ms shaders, 8 ms waiting for the card") != NULL);
	test_waits_at_a_checkpoint();
	said = test_said(test_frame_counts);
	test_check("each row counts just its own draws, triangles and backend commands",
		test_row_counts(said, "\n1\t", COUNT_COLUMNS(0, 5, 17, 1, 1, 0, 1)) &&
		test_row_counts(said, "\n2\t", COUNT_COLUMNS(0, 1, 4, 2, 1, 1, 0)) &&
		test_row_counts(said, "\n3\t", COUNT_COLUMNS(0, 0, 0, 0, 0, 0, 0)));
	test_check("untimed parts beyond the timing stack unwind to the right caller",
		strstr(test_said(test_nested_waits), "waits 1 1\n") != NULL);
	test_rare_parts_separate_work_from_sleep();
	test_all_parts_separate_work_from_sleep();

	said = test_said(test_log_burst);
	test_burst_limits_lines_and_counts_omissions(said);
	test_summary_counts_the_whole_burst(said);
	test_steady_delays_only_report_the_rate();
	said = test_said(test_log_low_rate);
	test_low_rate_report_accounts_for_each_picture(said);
	test_three_rate_reports_in_2000_pictures(said);
	test_brief_delays_and_50_hz_skip_the_rate_report();
	test_count_lines_after_slowdown();
	test_zero_disables_slow_frames();
	test_custom_limit_selects_only_the_longer_frame();
	test_drawing_times();
	test_queued_times();
	printf("slow frames' lines checked\n");
	return test_done();
}
