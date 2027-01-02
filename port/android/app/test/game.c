/* Stand in for the game while Test.java exercises the JNI bridge.
   Check incoming settings, drag angles and pad state, and supply a fixed run and log.
   The last function serves DiscTest.java instead: it gives the number of an open file. */
#include "app.h"
#include "../../host/screen.h"
#include "../../../runtime/host_waits.h"
#include <assert.h>
#include <jni.h>
#include <stdio.h>
#include <string.h>

static struct port_progress status;
static struct port_surface_times window = {3000000, 5000000, 8000000, 13000000,
	{.names = "6-7", .game = {12, 17}, .second = {3, 8}}};

struct port_surface_times port_surface_times(void) { return window; }
static int connected, film;

static const uint64_t WAIT_START_NS = 1000000000;
static const uint64_t PREPARATION_DUE_NS = 3000000000;

/* Bridge.start supplies the game folder, save folder and online setting.
   The first start leaves System Link off. The second turns it on and adds the player's choices
   for tilting, the picture, shading, simpler models, a second core, fast cores, finishing triangles on
   the graphics chip, showing the picture by it and the controller shown. */
static const struct port_setting_pair expected_settings[] = {
	{"HALO2_PORT_DRIVE_D", "/game/🎮"},
	{"HALO2_PORT_ROOT", "/saves"},
	{"PORT_ONLINE_WIFI", "1"},
	{"HALO2_PORT_TILT_AIM", "zoomed"},
	{"HALO2_PORT_TILT_AIM_SPEED", "2.5"},
	{"HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", "0"},
	{"HALO2_PORT_TILT_AIM_INVERT_VERTICAL", "1"},
	{"HALO2_PORT_WIDESCREEN", "1"},
	{"HALO2_PORT_WINDOW_FIT", "stretch"},
	{"HALO2_PORT_VULKAN_LIGHT", "0"},
	{"HALO2_PORT_MODEL_DETAIL", "four"},
	{"HALO2_PORT_SECOND_THREAD", "1"},
	{"HALO2_PORT_FAST_CORES", "1"},
	{"HALO2_PORT_VULKAN_CORNERS", "chip"},
	{"HALO2_PORT_WINDOW_DIRECT", "1"},
	{"HALO2_PORT_GAMEPAD_KIND", "slim"}
};
enum { bridge_settings = 3, all_settings = sizeof(expected_settings) / sizeof(expected_settings[0]) };

int port_start(const struct port_setting_pair *settings, size_t count)
{
	static int starts;
	assert(count == (starts++ ? all_settings : bridge_settings));
	for (size_t i = 0; i < count; i++)
	{
		assert(!strcmp(settings[i].name, expected_settings[i].name));
		const char *value = i == 2 && count == bridge_settings ? "0" : expected_settings[i].value;
		assert(!strcmp(settings[i].value, value));
	}
	window.fence += 100000;
	window.acquire += 600000;
	window.submit += 1900000;
	window.present += 3000000;
	film = 0;
	status = (struct port_progress){.state = PORT_RUNNING, .frames = 17, .nanoseconds = PREPARATION_DUE_NS - 1, .may_look = 2,
		.pictures = {.menus = {3, 51000000}, .levels = {2, 67000000}, .programs = 5, .waiting_since = WAIT_START_NS,
			.game = 32000000, .vertex = 7000000, .draw = 35000000, .wait = 15000000,
			.driver = 22000000, .show = 6000000, .pace = 1000000, .still = 11000000, .held = 14,
			.files = {[PORT_WORK_NONE] = 8000000, [PORT_WORK_CHECKPOINT] = 3000000,
				[PORT_WORK_LEVEL] = 9000000, [PORT_WORK_COPY] = 4000000,
				[PORT_WORK_SAVE] = 1000000, [PORT_WORK_FILE] = 2000000}}};
	return 0;
}

int port_film(int tap)
{
	/* The first tap reaches the two-second wait for the preparation
	   message. The next starts a film, which hides the message. */
	if (tap)
	{
		film = status.nanoseconds == PREPARATION_DUE_NS;
		status.nanoseconds = PREPARATION_DUE_NS;
		status.may_look = film ? 0 : 1;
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

/* Request a close while the game is running. Return 0 on success or -1 otherwise.
   Each successful request restarts the count. The third call to port_status after the latest request
   puts the game in PORT_STOPPING.
   port_stop puts it in PORT_ENDED. */
static int looks_until_end;
int port_close(void)
{
	if (status.state != PORT_RUNNING)
		return -1;
	looks_until_end = 3;
	return 0;
}

int port_stop(void)
{
	assert(status.state == PORT_RUNNING || status.state == PORT_STOPPING);
	status.state = PORT_ENDED;
	status.result = 2;
	status.may_look = 0;
	status.pictures.first_ns = 3500000000;
	return 0;
}

struct port_progress port_status(void)
{
	if (looks_until_end && !--looks_until_end)
		status.state = PORT_STOPPING;
	return status;
}

void port_pad(unsigned slot, const struct port_pad_state *pad)
{
	/* The game must never get an early Grenade from Fire. */
	if (slot == 0)
	{
		assert(pad && pad->touch == 2 && !pad->analog[6] && pad->analog[7] == 255);
		assert(!pad->right_x && !pad->right_y);
		assert(pad->drag_right > .52359f && pad->drag_right < .52360f);
		assert(pad->drag_down < -.26179f && pad->drag_down > -.26180f);
		return;
	}
	assert(slot == 2);
	connected = pad != NULL;
	if (pad)
	{
		enum { up_mask = 1 << 0, left_mask = 1 << 2 };
		enum { pressure_a = 0, pressure_next = 4, left_trigger = 6, right_trigger = 7 };
		assert(pad->buttons == (up_mask | left_mask));
		assert(pad->analog[pressure_a] == 255 && pad->analog[pressure_next] == 255);
		assert(pad->analog[left_trigger] == 128 && pad->analog[right_trigger] == 255);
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

/* Mix private paths and an email address with diagnostics the report should keep.
   Its @ is written as \x40, so that this file holds no address.
   As in a long run, the line on the way of shading is gone from the log by the end. */
void port_last(char *text, size_t size)
{
	const char *shading = status.state == PORT_ENDED ? "" : "graphics: the exact way of shading, as the player chose\n";
	snprintf(text, size, "%sPrivate user\nport link: game data: /Private user/maps\ngraphics: /Private/file\n"
		"sound: Private" "\x40" "example.org\nport app: no room for fixed place 0x1+2 (/Private file)\n"
		"low map (hex start+bytes) 123+abc 1000000+2000000(free list - test)\nport app: ended with status 2\n"
		"port app: tilting aims always, speed 1\n", shading);
}

/* The number of an open file. Android's ParcelFileDescriptor tells it, and a plain Java file keeps it to itself. */
JNIEXPORT jint JNICALL Java_io_github_kirklandsig_halo2port_DiscTest_number(JNIEnv *env, jclass cls, jobject descriptor)
{
	(void)cls;
	return (*env)->GetIntField(env, descriptor, (*env)->GetFieldID(env, (*env)->GetObjectClass(env, descriptor), "fd", "I"));
}
