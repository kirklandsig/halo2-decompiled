/* Plays a film in the game library, loaded as an app loads it: app_film_test LIBRARY WAVE NAME=VALUE...
   The settings name a drive with the film of film_in_app.py and WAVE as the file for the sound.
   The game is stopped in the middle of the film. The report has to tell of the film and its sound.
   A second start, with the sound off, has to say why the film is silent. */
#include "app_test_library.h"
#include "../../sound/output.h"
#include <sys/stat.h>
#include <unistd.h>

enum { SOUND_SECONDS = 3, STEREO_FRAME_BYTES = 2 * sizeof(int16_t) };
enum { SOUND_BYTES = SOUND_SECONDS * sound_output_rate * STEREO_FRAME_BYTES };
enum { MICROSECONDS_BETWEEN_LOOKS = 50000, MOST_SECONDS = 40 };
enum { MOST_LOOKS = MOST_SECONDS * 1000000 / MICROSECONDS_BETWEEN_LOOKS, MOST_SETTINGS = 32 };
static char report[PORT_LAST_BYTES];

/* Waits until the report says that the film plays, for as long as a slow emulator may need. "film: " alone is no sign of
   that: a line on what is wrong with the film can come first, and the log has a line of its own as the film closes. */
static void wait_for_film(void)
{
	for (int looks = 0; game.last(report, sizeof(report)), !strstr(report, "; it plays"); looks++)
	{
		const int waiting = looks < MOST_LOOKS && game.status().state != PORT_ENDED;
		if (!waiting)
			fputs(report, stderr);
		CHECK(waiting);
		usleep(MICROSECONDS_BETWEEN_LOOKS);
	}
}

/* Waits until SOUND_SECONDS of sound are in the wave file, for as long as a slow emulator may need. */
static void wait_for_sound(const char *wave)
{
	struct stat file = {0};
	for (int looks = 0; stat(wave, &file) || file.st_size < SOUND_BYTES; looks++)
	{
		CHECK(looks < MOST_LOOKS && game.status().state != PORT_ENDED);
		usleep(MICROSECONDS_BETWEEN_LOOKS);
	}
}

/* Stops the game while the film plays. Its thread for the sound has to go too. */
static void stop_in_the_film(void)
{
	CHECK(!game.stop());
	const struct port_progress end = game.status();
	CHECK(end.state == PORT_ENDED && !end.result && !end.stacks && !end.mappings);
}

int main(int argc, char **argv)
{
	struct port_setting_pair settings[MOST_SETTINGS];
	size_t count = 0;
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(argc >= 3 && argc - 3 < MOST_SETTINGS);
	for (int i = 3; i < argc; i++)
		settings[count++] = split_setting(argv[i]);
	open_library(argv[1]);

	CHECK(!game.start(settings, count));
	wait_for_film();
	fputs(report, stderr);
	CHECK(!strstr(report, "the film is silent"));
	CHECK(strstr(report, " pictures in ") && strstr(report, "sound at 44100 Hz in 2 channels; it plays\n"));
	wait_for_sound(argv[2]);
	stop_in_the_film();
	puts("PASS the report tells of the film and its sound, and the game stops in the middle of it");

	for (size_t i = 0; i < count; i++)
		if (!strcmp(settings[i].name, "HALO2_PORT_SOUND_WAV"))
			settings[i].value = "";
	CHECK(!game.start(settings, count));
	wait_for_film();
	stop_in_the_film();
	CHECK(strstr(report, "the game's sound goes nowhere: the film is silent; it plays\n"));
	puts("PASS with the sound off the report says why the film is silent");
	return 0;
}
