/* The lines of counts can wait for a slow disk. The window's own thread counts its
   messages meanwhile, so no line may be written while the counts are locked.
   clang --target=x86_64-linux-gnu -O1 -w -Iport/platform port/window/counts_order_test.c -pthread -o build/counts_order \
       && build/counts_order */
#define _GNU_SOURCE

#include "window_counts.c"

static char log_text[8192];
static int locked_writes;
static double clock_now = 100;

double port_window_clock(void) { return clock_now; }
const char *port_window_setting(const char *name) { return "2"; }
int port_window_player_port(void) { return 0; }
int port_window_refresh_wanted(void) { return 0; }

/* the log on a disk, which takes a line and looks whether the other thread could count */
static ssize_t slow_disk(void *unused, const char *text, size_t size)
{
	if (pthread_mutex_trylock(&port_window_counts_lock))
		locked_writes++;
	else
		pthread_mutex_unlock(&port_window_counts_lock);
	strncat(log_text, text, size);
	port_window_counted.now.events += !locked_writes; /* an event that comes while the line is written */
	return (ssize_t)size;
}

/* Two frames of 64 pixels and the lines that follow them. */
static void report(void)
{
	static unsigned char pixels[8 * 8 * 4] = {1};
	const struct port_window_frame frame = {.pixels = pixels, .width = 8, .height = 8, .pitch = 32};
	const struct port_window_picture picture = {.width = 8, .height = 8, .area_width = 8, .area_height = 8};
	log_text[0] = 0;
	port_window_count_frame(1, 0, 0.002, 0.001);
	port_window_count_frame(1, 0, 0.002, 0.001);
	clock_now += 1;
	port_window_counts_lines(&frame, &picture, 0);
}

static int failures;
static void line_has(const char *words)
{
	if (strstr(log_text, words))
		return;
	printf("FAIL no line has \"%s\" in\n%s", words, log_text);
	failures++;
}

int main(void)
{
	const cookie_io_functions_t calls = {.write = slow_disk};
	FILE *log = fopencookie(NULL, "w", calls);
	setvbuf(log, NULL, _IONBF, 0);
	stderr = log;
	port_window_counts_ask();
	port_window_count_opened(0.5, clock_now);
	port_window_count_taking(PORT_WINDOW_AT_FRAME, clock_now);
	port_window_count_taking(PORT_WINDOW_AT_FRAME, clock_now + 0.75);
	port_window_on_thread();
	port_window_on_thread_message(PORT_WINDOW_MESSAGE_INPUT, 0.004);
	report();
	line_has("2 frames shown (2.00 a second over the last 2), 0 events");
	line_has("between two takings of the events 0.750 s since the last line (0.750 s in the run)");
	line_has("the window's own thread: 1 messages since the last line, 4.000 ms in them");
	line_has("frame 2, 1.00 s after the window opened: 8 x 8, 1 of 64 pixels not black");
	report();
	line_has("4 frames shown (2.00 a second over the last 2)");
	line_has("between two takings of the events 0.000 s since the last line (0.750 s in the run)");
	line_has("the window's own thread: 0 messages since the last line, 0.000 ms in them");
	printf("%s %d writes while the counts were locked\n", locked_writes ? "FAIL" : "PASS", locked_writes);
	return locked_writes || failures;
}
