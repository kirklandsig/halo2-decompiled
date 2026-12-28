/* Test startup, pause, resume, shutdown and restart under QEMU with static Bionic.
   The last two starts have the wide picture and the one that is stretched over the screen,
   as a player chooses them in the app.
   Also check that Bionic lets only one writer at a time enter the shared log callback.
   Stand-ins supply the log and window calls without Android services. */
#define _GNU_SOURCE
#include "app.h"
#include "screen.h"
#include "../../window/window_backend.h"
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int __android_log_print(int priority, const char *tag, const char *format, ...)
{
	va_list values;
	(void)priority;
	assert(!strcmp(tag, "halo2-port"));
	va_start(values, format);
	int count = vfprintf(stderr, format, values);
	va_end(values);
	return count;
}

void port_window(struct ANativeWindow *window) { (void)window; }

/* How long each look at the running game waits for the next one. */
enum { POLL_INTERVAL_US = 50000 };

/* Where the game's window places its picture on a phone of 20:9. */
enum { PHONE_WIDTH = 2400, PHONE_HEIGHT = 1080 };
static atomic_uint picture_left, picture_width;

int port_android_show(const struct port_frame *frame)
{
	unsigned across, down;
	frame->fit(frame, PHONE_WIDTH, PHONE_HEIGHT, &across, &down);
	atomic_store(&picture_left, frame->picture->x);
	atomic_store(&picture_width, frame->picture->width);
	return 0;
}
void port_android_screen_driver(int answers) { (void)answers; }

/* Checks that the shared log stream calls only one writer callback at a time.
   The callback delays its return to catch another writer entering before it leaves. */
static int write_chunk(void *cookie, const char *bytes, int size)
{
	atomic_int *inside = cookie;
	(void)bytes;
	assert(atomic_fetch_add(inside, 1) == 0);
	usleep(50);
	atomic_fetch_sub(inside, 1);
	return size;
}

static void *write_lines(void *stream)
{
	for (int i = 0; i < 200; i++)
		fprintf(stream, "number %d\n", i);
	return NULL;
}

static void check_log_stream(void)
{
	atomic_int inside = 0;
	pthread_t writers[4];
	FILE *stream = funopen(&inside, NULL, write_chunk, NULL, NULL);
	assert(stream && !setvbuf(stream, NULL, _IONBF, 0));
	for (int i = 0; i < 4; i++)
		assert(!pthread_create(&writers[i], NULL, write_lines, stream));
	for (int i = 0; i < 4; i++)
		assert(!pthread_join(writers[i], NULL));
	assert(!fclose(stream));
	puts("PASS Bionic serializes log callbacks from four writers");
}

/* Return 1 once the menu appears in the log and enough frames have passed, or 0 on early exit. */
static int wait_for_menu(uint64_t minimum_frames, char *log, size_t size)
{
	for (;;)
	{
		usleep(POLL_INTERVAL_US);
		struct port_progress p = port_status();
		port_last(log, size);
		if (p.state == PORT_ENDED)
			return 0;
		if (p.frames >= minimum_frames && strstr(log, "mainmenu.map"))
			return 1;
	}
}

/* Start the game with the supplied settings and check the picture's width and horizontal position on the phone.
   The test leaves the graphics driver at its default. It has no Vulkan driver or window, so nothing is shown.
   Return 1 if the game reaches the menu, the picture has the expected width and is centered horizontally,
   and the game stops successfully. Return 0 otherwise. */
static int start_and_place(const struct port_setting_pair *settings, size_t count, unsigned width)
{
	char log[4096];
	atomic_store(&picture_width, 0);
	if (port_start(settings, count))
		return 0;
	int runs = wait_for_menu(1, log, sizeof(log));
	while (runs && !atomic_load(&picture_width) && port_status().state != PORT_ENDED)
		usleep(POLL_INTERVAL_US);
	if (port_stop() || !runs || port_status().result)
		return 0;
	return atomic_load(&picture_width) == width && atomic_load(&picture_left) == (PHONE_WIDTH - width) / 2;
}

int main(int argc, char **argv)
{
	if (argc != 4)
		return 2;
	check_log_stream();
	struct port_setting_pair settings[] = {
		{"HALO2_PORT_ROOT", argv[1]}, {"HALO2_PORT_DRIVE_D", argv[2]},
		{"HALO2_PORT_FRAME_FILE", argv[3]}, {"HALO2_PORT_FRAME_FILE_SECONDS", "0.15"},
		{"HALO2_PORT_WINDOW", "0"}, {"HALO2_PORT_GRAPHICS", "software"},
		{"HALO2_PORT_RASTER_THREADS", "4"}, {"HALO2_PORT_SOUND_OUTPUT", ""},
		{"PORT_ONLINE_ADDRESS", "off"}
	};
	char log[4096];
	fprintf(stderr, "Bionic page size %ld\n", sysconf(_SC_PAGESIZE));
	if (port_start(settings, sizeof(settings) / sizeof(*settings)))
		return 1;
	if (!wait_for_menu(150, log, sizeof(log)))
	{
		fprintf(stderr, "%s\n", log);
		port_stop();
		return 1;
	}
	if (port_pause() || port_status().state != PORT_PAUSED || port_resume() || port_stop())
		return 1;
	struct port_progress end = port_status();
	port_last(log, sizeof(log));
	if (end.state != PORT_ENDED || end.result || end.stacks || end.mappings || !strstr(log, "ended with status 0"))
		return 1;
	puts("PASS Bionic start, log, pause, resume and stop");

	enum { normal_width = PHONE_HEIGHT * 4 / 3, wide_width = PHONE_HEIGHT * 16 / 9 };
	struct port_setting_pair chosen[] = {settings[0], settings[1], {"HALO2_PORT_WIDESCREEN", "1"}};
	if (!start_and_place(chosen, 2, normal_width))
		return 1;
	puts("PASS restart with only the two folders and no surface, 4:3");
	if (!start_and_place(chosen, 3, wide_width))
		return 1;
	puts("PASS restart with the wide picture, 16:9");
	chosen[2] = (struct port_setting_pair){"HALO2_PORT_WINDOW_FIT", "stretch"};
	if (!start_and_place(chosen, 3, PHONE_WIDTH))
		return 1;
	puts("PASS restart with the picture stretched over the phone");
	return 0;
}
