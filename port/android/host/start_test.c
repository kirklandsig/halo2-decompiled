/* The library's real outer link with static Bionic. No window, log
   service or audio server in qemu-user. */
#include "app.h"
#include "screen.h"
#include <assert.h>
#include <stdarg.h>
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
int port_android_show(port_paint *paint, void *frame) { (void)paint; (void)frame; return 0; }

int main(int argc, char **argv)
{
	if (argc != 4)
		return 2;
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
	for (;;)
	{
		usleep(50000);
		struct port_progress p = port_status();
		port_last(log, sizeof(log));
		if (p.state == PORT_ENDED)
		{
			fprintf(stderr, "%s\n", log);
			port_stop();
			return 1;
		}
		if (p.frames >= 150 && strstr(log, "mainmenu.map"))
			break;
	}
	if (port_pause() || port_status().state != PORT_PAUSED || port_resume() || port_stop())
		return 1;
	struct port_progress end = port_status();
	port_last(log, sizeof(log));
	if (end.state != PORT_ENDED || end.result || end.stacks || end.mappings || !strstr(log, "ended with status 0"))
		return 1;
	puts("PASS Bionic start, log, pause, resume and stop");
	/* The package only has to supply the two folders. With the
	   static linker there is no Vulkan driver and no native window. */
	if (port_start(settings, 2))
		return 1;
	for (;;)
	{
		usleep(50000);
		struct port_progress p = port_status();
		port_last(log, sizeof(log));
		if (p.state == PORT_ENDED)
		{
			port_stop();
			return 1;
		}
		if (p.frames && strstr(log, "mainmenu.map"))
			break;
	}
	if (port_stop() || port_status().result)
		return 1;
	puts("PASS restart with only the two folders and no surface");
	return 0;
}
