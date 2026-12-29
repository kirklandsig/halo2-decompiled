/* Test startup, pause, resume, close, shutdown and restart under QEMU with static Bionic.
   Two starts have the wide picture and the one that is stretched over the screen, as a player
   chooses them in the app. In the last start the game plays a film with sound.
   Also check that Bionic lets only one writer at a time enter the shared log callback.
   port/android/test.py names PICTURE_FRAME, the frame whose picture the first start writes.
   Stand-ins supply the log and window calls without Android services.
   Run by port/android/test.py: ROOT DRIVE FRAME FILM_DRIVE WAVE. ROOT is the game's private folder
   and DRIVE an empty disc folder. FRAME is the picture that the game writes. FILM_DRIVE is a disc
   folder with the film of film_in_app.py, and WAVE gets the film's sound. */
#define _GNU_SOURCE
#include "app.h"
#include "screen.h"
#include "../../sound/output.h"
#include "../../window/window_backend.h"
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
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

/* Wait until the log has spoken of the menu's map, which the empty drive of this test does not have, and at least
   minimum_frames frames have passed. Return 1 then, or 0 if the game ends first.
   The log is short: on a busy PC its lines on slow frames can push the map's line out before the frames have passed, so
   asked_for_map remembers that it was there. */
static int wait_for_menu_map(uint64_t minimum_frames, char *log, size_t size)
{
	int asked_for_map = 0;
	for (;;)
	{
		usleep(POLL_INTERVAL_US);
		struct port_progress p = port_status();
		port_last(log, size);
		if (p.state == PORT_ENDED)
			return 0;
		asked_for_map |= strstr(log, "mainmenu.map") != NULL;
		if (asked_for_map && p.frames >= minimum_frames)
			return 1;
	}
}

/* Start the game with the supplied settings and check the picture's width and horizontal position on the phone.
   The test leaves the graphics driver at its default. It has no Vulkan driver or window, so nothing is shown.
   Return 1 if the game asks for the menu's map, hands over a frame and stops with the result 0, and the frame's picture
   has the expected width and is centered horizontally. Return 0 otherwise. */
static int start_and_place(const struct port_setting_pair *settings, size_t count, unsigned width)
{
	char log[PORT_LAST_BYTES];
	atomic_store(&picture_width, 0);
	if (port_start(settings, count))
		return 0;
	int runs = wait_for_menu_map(1, log, sizeof(log));
	while (runs && !atomic_load(&picture_width) && port_status().state != PORT_ENDED)
		usleep(POLL_INTERVAL_US);
	if (port_stop() || !runs || port_status().result)
		return 0;
	return atomic_load(&picture_width) == width && atomic_load(&picture_left) == (PHONE_WIDTH - width) / 2;
}

/* Start the game and end it as the player does in the app, by the close. Outside a campaign level it ends at its next
   frame, by the window's own code, with nothing left for the stop but to join. Return 1 if it does. */
static int close_the_game(const struct port_setting_pair *settings, size_t count)
{
	static char log[PORT_LAST_BYTES];
	if (port_start(settings, count))
		return 0;
	const int asked = wait_for_menu_map(1, log, sizeof(log)) && !port_close();
	while (asked && port_status().state != PORT_ENDED)
		usleep(POLL_INTERVAL_US);
	port_last(log, sizeof(log));
	return !port_stop() && asked && !port_status().result && strstr(log, "port window: the window was closed");
}

/* Play the film of film_in_app.py until SOUND_SECONDS of its sound are in the wave file, a minute at most, and stop the game
   in the middle of it. Return 1 if so much sound came, the app was told that a film plays, the game stopped with the result
   0 and nothing of its memory left, and the report tells of a stereo track and of no silence. Return 0 otherwise. */
static int play_film(const struct port_setting_pair *settings, size_t count, const char *wave)
{
	enum { SOUND_SECONDS = 3, STEREO_FRAME_BYTES = 2 * sizeof(int16_t), MOST_SECONDS = 60 };
	enum { sound_bytes = SOUND_SECONDS * sound_output_rate * STEREO_FRAME_BYTES };
	enum { most_looks = MOST_SECONDS * 1000000 / POLL_INTERVAL_US };
	static char report[PORT_LAST_BYTES];
	struct stat file = {0};
	int shown = 0, looks = 0;
	if (port_start(settings, count))
		return 0;
	for (; looks < most_looks && port_status().state != PORT_ENDED && file.st_size < sound_bytes; looks++)
	{
		usleep(POLL_INTERVAL_US);
		shown |= port_film(0);
		if (stat(wave, &file))
			file.st_size = 0;
	}
	if (port_stop())
		return 0;
	const struct port_progress end = port_status();
	port_last(report, sizeof(report));
	return shown && !end.result && !end.stacks && !end.mappings && file.st_size >= sound_bytes &&
		strstr(report, "sound at 44100 Hz in 2 channels; it plays\n") && !strstr(report, "the film is silent");
}

/* The arguments are the folder for saves, the game's drive, the file for its picture, the film's drive and the file for the
   film's sound. port/android/test.py makes them. */
int main(int argc, char **argv)
{
	enum { FRAMES_BEFORE_PAUSE = 150 };
	if (argc != 6)
		return 2;
	check_log_stream();
	struct port_setting_pair settings[] = {
		{"HALO2_PORT_ROOT", argv[1]}, {"HALO2_PORT_DRIVE_D", argv[2]},
		{"HALO2_PORT_FRAME_FILE", argv[3]}, {"HALO2_PORT_FRAME_NUMBER", PICTURE_FRAME},
		{"HALO2_PORT_WINDOW", "0"}, {"HALO2_PORT_GRAPHICS", "software"},
		{"HALO2_PORT_RASTER_THREADS", "4"}, {"HALO2_PORT_SOUND_OUTPUT", ""},
		{"PORT_ONLINE_ADDRESS", "off"}
	};
	char log[PORT_LAST_BYTES];
	fprintf(stderr, "Bionic page size %ld\n", sysconf(_SC_PAGESIZE));
	if (port_start(settings, sizeof(settings) / sizeof(*settings)))
		return 1;
	if (!wait_for_menu_map(FRAMES_BEFORE_PAUSE, log, sizeof(log)))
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
	if (!close_the_game(chosen, 2))
		return 1;
	puts("PASS the player's close ends the game by itself");

	const struct port_setting_pair film[] = {settings[0], {"HALO2_PORT_DRIVE_D", argv[4]}, {"HALO2_PORT_SOUND_WAV", argv[5]},
		{"HALO2_PORT_WINDOW", "0"}, {"HALO2_PORT_GRAPHICS", "software"}, {"PORT_ONLINE_ADDRESS", "off"}};
	if (!play_film(film, sizeof(film) / sizeof(*film), argv[5]))
		return 1;
	puts("PASS a film with sound, and the report tells of both");
	return 0;
}
