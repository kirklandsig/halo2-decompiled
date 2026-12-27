/* Test startup, pause, resume, shutdown and restart under QEMU with static Bionic.
   Also check that Bionic lets only one writer at a time enter the shared log callback.
   Stand-ins supply the log and window calls without Android services. */
#define _GNU_SOURCE
#include "app.h"
#include "screen.h"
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
int port_android_show(const struct port_frame *frame)
{
	(void)frame;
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
		usleep(50000);
		struct port_progress p = port_status();
		port_last(log, size);
		if (p.state == PORT_ENDED)
			return 0;
		if (p.frames >= minimum_frames && strstr(log, "mainmenu.map"))
			return 1;
	}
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

	/* Restart with just the root and drive D settings. Leave the graphics
	   defaults in place even though this test has no Vulkan driver or window. */
	if (port_start(settings, 2))
		return 1;
	if (!wait_for_menu(1, log, sizeof(log)))
	{
		port_stop();
		return 1;
	}
	if (port_stop() || port_status().result)
		return 1;
	puts("PASS restart with only the two folders and no surface");
	return 0;
}
