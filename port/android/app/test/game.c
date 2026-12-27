/* Stand in for the game while Test.java exercises the JNI bridge.
   Check incoming settings and pad state, and supply a fixed run and log. */
#include "app.h"
#include "../../../runtime/host_waits.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct port_progress status;
static int connected, film;

/* The player's choice for tilting, which Test.java sends along: zoomed, at a speed of 2.5, up and down swapped. */
static void check_tilt_settings(const struct port_setting_pair *settings)
{
	static const struct port_setting_pair wanted[] = {
		{"HALO2_PORT_TILT_AIM", "zoomed"}, {"HALO2_PORT_TILT_AIM_SPEED", "2.5"},
		{"HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", "0"}, {"HALO2_PORT_TILT_AIM_INVERT_VERTICAL", "1"}};
	for (int i = 0; i < 4; i++)
		assert(!strcmp(settings[i].name, wanted[i].name) && !strcmp(settings[i].value, wanted[i].value));
}

int port_start(const struct port_setting_pair *files, size_t count)
{
	static int starts;
	assert(count == (starts++ ? 7u : 3u));
	if (count == 7)
		check_tilt_settings(files + 3);
	assert(!strcmp(files[0].name, "HALO2_PORT_DRIVE_D") && !strcmp(files[0].value, "/game/🎮"));
	assert(!strcmp(files[1].name, "HALO2_PORT_ROOT") && !strcmp(files[1].value, "/saves"));
	assert(!strcmp(files[2].value, "off"));
	film = 0;
	status = (struct port_progress){.state = PORT_RUNNING, .frames = 17, .nanoseconds = 2999999999,
		.pictures = {.menus = {3, 51000000}, .levels = {2, 67000000}, .programs = 5, .waiting_since = 1000000000,
			.game = 32000000, .vertex = 7000000, .draw = 35000000, .wait = 15000000,
			.driver = 22000000, .show = 6000000, .pace = 1000000, .still = 11000000, .held = 14,
			.files = {[PORT_WORK_NONE] = 8000000, [PORT_WORK_CHECKPOINT] = 3000000,
				[PORT_WORK_LEVEL] = 9000000, [PORT_WORK_COPY] = 4000000,
				[PORT_WORK_SAVE] = 1000000, [PORT_WORK_FILE] = 2000000}}};
	return 0;
}

struct port_progress port_status(void) { return status; }
int port_film(int tap)
{
	/* The first tap reaches the two-second wait for the preparation
	   message. The next starts a film, which hides the message. */
	if (tap)
	{
		film = status.nanoseconds == 3000000000;
		status.nanoseconds = 3000000000;
	}
	return status.state == PORT_RUNNING && film;
}

int port_pause(void)
{
	assert(status.state == PORT_RUNNING);
	status.state = PORT_PAUSED;
	return 0;
}

int port_resume(void)
{
	assert(status.state == PORT_PAUSED);
	status.state = PORT_RUNNING;
	return 0;
}

int port_stop(void)
{
	assert(status.state == PORT_RUNNING);
	status.state = PORT_ENDED;
	status.result = 2;
	status.pictures.first_ns = 3500000000;
	return 0;
}

void port_pad(unsigned slot, const struct port_pad_state *pad)
{
	assert(slot == 2);
	connected = pad != NULL;
	if (pad)
	{
		assert(pad->buttons == 5 && pad->analog[0] == 255 && pad->analog[4] == 255);
		assert(pad->analog[6] == 128 && pad->analog[7] == 255);
		assert(!pad->left_x && pad->left_y == 32767 && pad->right_x == -32768 && pad->right_y == -32768);
		assert(!pad->touch);
	}
}

/* Return true while the game is running. Check that Test.java sends either
   two zeros to ask whether the game accepts turns or the expected turn. */
int port_tilt(float right, float down)
{
	assert((!right && !down) || (right == .25f && down == -.5f));
	return status.state == PORT_RUNNING;
}

struct port_motors port_rumble(unsigned slot)
{
	assert(slot == 2);
	return (struct port_motors){0, connected ? 65535 : 0};
}

/* Mix private paths and an email address with diagnostics the report should keep. */
void port_last(char *text, size_t size)
{
	snprintf(text, size, "Private user\nport link: game data: /Private user/maps\ngraphics: /Private/file\n"
		"sound: Private" "\x40" "example.org\nport app: no room for fixed place 0x1+2 (/Private file)\n"
		"low map (hex start+bytes) 123+abc 1000000+2000000(free list - test)\nport app: ended with status 2\n"
		"port app: tilting aims always, speed 1\n");
}
